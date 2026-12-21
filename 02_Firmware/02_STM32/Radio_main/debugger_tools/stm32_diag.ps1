<#
  stm32_diag.ps1 - diagnoza zawieszonego / dzialajacego STM32 (FreeRTOS) BEZ RESETU
  Uzycie: stm32_diag.bat [-Elf sciezka\plik.elf] [-Samples 3]   (opis: README_stm32_diag.md)

  Co robi (polaczenie SWD w trybie HOTPLUG - rdzen zatrzymany na chwile, potem dziala dalej):
   1. kilka probek PC/LR -> czy program stoi w miejscu i w jakiej funkcji (addr2line)
   2. wyjatek (IPSR): HardFault itp. + rejestry SCB (CFSR/HFSR/MMFAR/BFAR) + adres instrukcji z bledem
   3. biezacy task (pxCurrentTCB) + lista WSZYSTKICH taskow: stan, priorytet, zapas stosu,
      kontrola spojnosci TCB (wykrywa nadpisanie TCB przez przepelnienie stosu sasiada)
   4. sterta FreeRTOS: wolne teraz / minimum od startu
  Warunki: ST-Link podlaczony, sesja debug w STM32CubeIDE ROZLACZONA,
           ELF zgodny z wgranym firmware (inaczej nazwy funkcji / adresy beda bledne).
#>
param(
    [string]$Elf = "",
    [int]$Samples = 3
)
$ErrorActionPreference = "Stop"
trap { Write-Host ""; Write-Host ("BLAD: " + $_.Exception.Message) -ForegroundColor Red; exit 1 }

# ---------- narzedzia ----------
$cli = "C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe"
if (-not (Test-Path $cli)) { $c = Get-Command STM32_Programmer_CLI.exe -ErrorAction SilentlyContinue; if ($c) { $cli = $c.Source } else { throw "Brak STM32_Programmer_CLI.exe" } }
$tc = Get-ChildItem "C:\ST\STM32CubeIDE*\STM32CubeIDE\plugins\*gnu-tools-for-stm32*\tools\bin" -Directory -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1
if (-not $tc) { throw "Brak toolchaina arm-none-eabi z STM32CubeIDE (C:\ST\...)" }
$nm  = Join-Path $tc.FullName "arm-none-eabi-nm.exe"
$a2l = Join-Path $tc.FullName "arm-none-eabi-addr2line.exe"
if ($Elf -eq "") {   # domyslnie: najnowszy *.elf w ..\Debug (skrypt w <projekt>\tools)
    $e = Get-ChildItem (Join-Path $PSScriptRoot "..\Debug") -Filter *.elf -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
    if (-not $e) { throw "Nie znaleziono *.elf w ..\Debug - podaj: stm32_diag.bat -Elf sciezka\plik.elf" }
    $Elf = $e.FullName
}
if (-not (Test-Path $Elf)) { throw "Nie ma pliku ELF: $Elf" }
$Elf = (Resolve-Path $Elf).Path
$report = Join-Path $env:TEMP "stm32_diag_last.txt"
$out = New-Object System.Collections.Generic.List[string]
function Say([string]$s) { Write-Host $s; $out.Add($s) }

function Run-Cli([string[]]$a) {
    $r = & $cli -c port=SWD mode=HOTPLUG @a 2>&1 | Out-String
    if ($r -match "ST-LINK error|No STM32 target found|No debug probe detected|Error: ST-LINK|DEV_CONNECT_ERR|DEV_USB_COMM_ERR") {
        $why = ($r -split "`r?`n" | Where-Object { $_ -match "rror" } | Select-Object -First 3) -join "; "
        throw "Brak polaczenia z STM32 przez ST-Link ($why). Sprawdz: kabel / zasilanie plytki, sesja debug w CubeIDE / OpenOCD / CubeProgrammer GUI zamkniete (sonda moze byc uzywana tylko przez jeden program)."
    }
    return $r
}
function Get-Reg([string]$txt, [string]$name) {
    if ($txt -match "(?m)^\s*$name\s*=\s*0x([0-9A-Fa-f]+)") { return [Convert]::ToUInt32($Matches[1], 16) }
    return $null
}
function Where-Addr([uint32]$addr) {
    if ($addr -ge [uint32]4294967040) { return "EXC_RETURN (rdzen w obsludze wyjatku - patrz sekcja Wyjatek)" }   # 0xFFFFFF00..
    $r = & $a2l -f -C -i -s -e $Elf ("0x{0:X8}" -f $addr) 2>$null
    $parts = @(); for ($i = 0; $i -lt $r.Count; $i += 2) { $parts += ("{0} ({1})" -f $r[$i], $r[$i + 1]) }
    $s = ($parts -join " <- inline w ")
    if ($s -match "^\?\?") { return "?? - adres poza kodem programu (zly wskaznik funkcji / uszkodzony stos / ELF niezgodny z firmware)" }
    return $s
}

# ---------- symbole ----------
$sym = @{}
$symSize = @{}
& $nm -S $Elf | ForEach-Object {
    $f = $_ -split "\s+"
    if ($f.Count -ge 4) { $sym[$f[3]] = [Convert]::ToUInt32($f[0], 16); $symSize[$f[3]] = [Convert]::ToUInt32($f[1], 16) }
    elseif ($f.Count -eq 3) { $sym[$f[2]] = [Convert]::ToUInt32($f[0], 16) }
}
foreach ($s in "_sdata","_ebss","pxCurrentTCB","pxReadyTasksLists","xDelayedTaskList1","xDelayedTaskList2","xPendingReadyList","xSuspendedTaskList","xTasksWaitingTermination","ucHeap") {
    if (-not $sym.ContainsKey($s)) { throw "W ELF brak symbolu $s" }
}

Say ("==== STM32 diag {0}   ELF: {1} ({2}) ====" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $Elf, (Get-Item $Elf).LastWriteTime)

# ---------- 1. probki PC ----------
$dumpBase = $sym["_sdata"]; $dumpSize = $sym["_ebss"] - $dumpBase
$bin = Join-Path $env:TEMP "stm32_diag_ram.bin"
$pcs = @(); $last = $null
for ($i = 1; $i -le $Samples; $i++) {
    $a = @("-halt", "-coreReg")
    if ($i -eq $Samples) { $a += @("-r32", "0xE000ED28", "20", "-u", ("0x{0:X8}" -f $dumpBase), ("0x{0:X}" -f $dumpSize), $bin) }
    $r = Run-Cli $a
    $pc = Get-Reg $r "PC"; $lr = Get-Reg $r "LR"
    if ($null -eq $pc) { throw "Nie udalo sie odczytac rejestrow:`n$r" }
    $where = Where-Addr $pc
    $pcs += $where   # funkcja + linia (petla for(;;) przy -O0 = 2 instrukcje, rozne PC w tej samej linii)
    Say ("probka {0}: PC=0x{1:X8} {2}" -f $i, $pc, $where)
    Say ("          LR=0x{0:X8} {1}" -f $lr, (Where-Addr ($lr -band 0xFFFFFFFE)))
    $last = $r
    if ($i -lt $Samples) { Start-Sleep -Milliseconds 700 }
}
$sameLine = (@($pcs | Select-Object -Unique)).Count -eq 1
$irqOff = ((Get-Reg $last "PRIMASK") -ne 0) -or ((Get-Reg $last "BASEPRI") -ne 0) -or ((Get-Reg $last "FAULTMASK") -ne 0)
$inExc = ((Get-Reg $last "xPSR") -band 0x1FF) -ne 0
if ($sameLine -and ($irqOff -or $inExc)) { Say ">>> PROGRAM STOI: PC za kazdym razem w tej samej linii, przerwania wylaczone / wyjatek (petla configASSERT / hook / HardFault)" }
elseif ($sameLine) { Say ">>> PC za kazdym razem w tej samej linii, przerwania wlaczone: bezczynnosc (IDLE) albo petla aktywna - sprawdz 'Biezacy task' (wiecej probek: -Samples 10)" }
else { Say ">>> Program dziala (PC sie zmienia)" }

# ---------- 2. wyjatek ----------
$xpsr = Get-Reg $last "xPSR"; $ipsr = $xpsr -band 0x1FF
$excNames = @{0="brak (kod taska / main)";2="NMI";3="HardFault";4="MemManage";5="BusFault";6="UsageFault";11="SVCall";14="PendSV";15="SysTick"}
$en = if ($excNames.ContainsKey([int]$ipsr)) { $excNames[[int]$ipsr] } else { "przerwanie IRQ{0}" -f ($ipsr - 16) }
Say ("Wyjatek (IPSR={0}): {1}" -f $ipsr, $en)
$scb = @()
foreach ($m in [regex]::Matches($last, "(?m)^0xE000ED[0-9A-F]{2}\s*:\s*(.*)$")) { $scb += ($m.Groups[1].Value.Trim() -split "\s+") }
if ($scb.Count -ge 5) {
    $cfsr = [Convert]::ToUInt32($scb[0],16); $hfsr = [Convert]::ToUInt32($scb[1],16); $mmfar = [Convert]::ToUInt32($scb[3],16); $bfar = [Convert]::ToUInt32($scb[4],16)
    Say ("SCB: CFSR=0x{0:X8} HFSR=0x{1:X8} MMFAR=0x{2:X8} BFAR=0x{3:X8}" -f $cfsr, $hfsr, $mmfar, $bfar)
    $bits = [ordered]@{0="IACCVIOL (MemManage: wykonanie z zabronionego adresu)";1="DACCVIOL (MemManage: dostep do danych)";7="MMARVALID (MMFAR wazny)";
        8="IBUSERR";9="PRECISERR (BusFault precyzyjny)";10="IMPRECISERR (BusFault nieprecyzyjny - np. zapis DMA/bufor)";11="UNSTKERR";12="STKERR (blad przy odkladaniu na stos - przepelnienie?)";15="BFARVALID (BFAR wazny)";
        16="UNDEFINSTR";17="INVSTATE (skok na adres parzysty / zly wskaznik funkcji)";18="INVPC";19="NOCP (FPU wylaczone)";24="UNALIGNED";25="DIVBYZERO"}
    foreach ($e in $bits.GetEnumerator()) { if ($cfsr -band ([uint32]1 -shl [int]$e.Key)) { Say ("     CFSR: " + $e.Value) } }   # GetEnumerator: OrderedDictionary[int] = pozycja, nie klucz
    if ($hfsr -band 0x40000000) { Say "     HFSR: FORCED (eskalacja z MemManage/BusFault/UsageFault - patrz CFSR)" }
    if ($hfsr -band 0x2) { Say "     HFSR: VECTTBL (blad odczytu tablicy wektorow)" }
}
if ($ipsr -ge 2 -and $ipsr -le 6) {
    $lr = Get-Reg $last "LR"
    $sp = if ($lr -band 0x4) { Get-Reg $last "PSP" } else { Get-Reg $last "MSP" }
    $r = Run-Cli @("-r32", ("0x{0:X8}" -f ($sp + 0x14)), "8")
    $w = @(); foreach ($m in [regex]::Matches($r, "(?m)^0x[0-9A-F]{8}\s*:\s*(.*)$")) { $w += ($m.Groups[1].Value.Trim() -split "\s+") }
    if ($w.Count -ge 2) {
        $slr = [Convert]::ToUInt32($w[0],16); $spc = [Convert]::ToUInt32($w[1],16)
        Say ("Instrukcja z bledem (PC ze stosu wyjatku): 0x{0:X8} {1}" -f $spc, (Where-Addr $spc))
        Say ("                     wywolana z (LR):       0x{0:X8} {1}" -f $slr, (Where-Addr ($slr -band 0xFFFFFFFE)))
    }
}

# ---------- 3. taski (z jednego spojnego zrzutu RAM) ----------
$ram = [IO.File]::ReadAllBytes($bin)
function Test-InDump([uint32]$a) { return ($a -ge $dumpBase) -and ($a + 4 -le $dumpBase + $ram.Length) }
function Read-Ram32([uint32]$a) { if (-not (Test-InDump $a)) { return $null }; return [BitConverter]::ToUInt32($ram, [int]($a - $dumpBase)) }
function Read-TaskName([uint32]$a) {
    if (-not (Test-InDump $a)) { return "?" }
    $o = [int]($a - $dumpBase); $s = ""
    for ($k = 0; $k -lt 16; $k++) { $c = $ram[$o + $k]; if ($c -eq 0) { break }; if ($c -lt 32 -or $c -gt 126) { $s += "?" } else { $s += [char]$c } }
    if ($s -eq "") { return "<PUSTA NAZWA>" }; return $s
}
$cur = Read-Ram32 $sym["pxCurrentTCB"]
Say ("Biezacy task: {0} (TCB 0x{1:X8})" -f (Read-TaskName ($cur + 0x34)), $cur)

$lists = New-Object System.Collections.Generic.List[object]
$maxPrio = [int]($symSize["pxReadyTasksLists"] / 20)   # configMAX_PRIORITIES (List_t = 20 B)
for ($p = 0; $p -lt $maxPrio; $p++) { $lists.Add(@(($sym["pxReadyTasksLists"] + 20 * $p), "Ready")) }
$lists.Add(@($sym["xDelayedTaskList1"], "Blocked(czas)")); $lists.Add(@($sym["xDelayedTaskList2"], "Blocked(czas)"))
$lists.Add(@($sym["xPendingReadyList"], "PendingReady")); $lists.Add(@($sym["xSuspendedTaskList"], "Blocked/Susp"))
$lists.Add(@($sym["xTasksWaitingTermination"], "Usuwany"))
$heapLo = $sym["ucHeap"]; $heapSize = $symSize["ucHeap"]; $heapHi = $heapLo + $heapSize
$tasks = @()
foreach ($L in $lists) {
    $lst = [uint32]$L[0]; $end = $lst + 8; $item = Read-Ram32 ($lst + 12); $n = 0
    while ($null -ne $item -and $item -ne $end -and $n -lt 64) {
        $tcb = $item - 4; $n++
        $name = Read-TaskName ($tcb + 0x34); $prio = Read-Ram32 ($tcb + 0x2C); $pxStack = Read-Ram32 ($tcb + 0x30); $top = Read-Ram32 $tcb
        $ok = ((Read-Ram32 ($tcb + 0x10)) -eq $tcb) -and ((Read-Ram32 ($tcb + 0x24)) -eq $tcb) -and ($null -ne $pxStack) -and (Test-InDump $pxStack)
        $free = "?"; $size = "?"
        if ($pxStack -and (Test-InDump $pxStack)) {
            $f = 0; $a = $pxStack; while ((Test-InDump $a) -and (Read-Ram32 $a) -eq [uint32]2779096485) { $f++; $a += 4 }; $free = $f * 4
            if ($pxStack -ge $heapLo + 8 -and $pxStack -lt $heapHi) { $bs = (Read-Ram32 ($pxStack - 4)) -band 0x7FFFFFFF; if ($bs -gt 8) { $size = $bs - 8 } }
        }
        $warn = ""
        if (-not $ok) { $warn = "!!! TCB USZKODZONY (pvOwner/pxStack nadpisane - przepelnienie stosu taska lezacego WYZEJ w pamieci?)" }
        elseif ($free -is [int] -and $free -eq 0) { $warn = "!!! STOS PRZEPELNIONY (brak wzorca 0xA5)" }
        elseif ($free -is [int] -and $free -lt 128) { $warn = "! maly zapas stosu" }
        $tasks += [pscustomobject]@{ Task = $name; Stan = $L[1]; Prio = $prio; StosB = $size; WolneB = $free; TCB = ("0x{0:X8}" -f $tcb); Uwagi = $warn }
        $item = Read-Ram32 ($item + 4)
    }
}
Say ""
Say ("Taski ({0}); WolneB = najmniejszy zapas stosu od startu (bajty), StosB = rozmiar (tylko stosy ze sterty FreeRTOS):" -f $tasks.Count)
($tasks | Format-Table -AutoSize | Out-String -Width 200).TrimEnd() -split "`r?`n" | ForEach-Object { Say $_ }

# ---------- 4. sterta ----------
if ($sym.ContainsKey("xFreeBytesRemaining")) {
    Say ("Sterta FreeRTOS: wolne {0} B, minimum od startu {1} B (z {2})" -f (Read-Ram32 $sym["xFreeBytesRemaining"]), (Read-Ram32 $sym["xMinimumEverFreeBytesRemaining"]), $heapSize)
}
$out | Set-Content -Path $report -Encoding UTF8
Write-Host ""
Write-Host "Raport zapisany: $report"
