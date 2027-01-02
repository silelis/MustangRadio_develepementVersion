#!/usr/bin/env python3
"""Dokumentacja HTML kodu firmware (ESP32 + STM32) w wybranych jezykach. Windows i Linux.

Uzycie: dwuklik albo "python3 make_documentation.py" - menu obslugiwane strzalkami, Enter i Esc.
Gdy ustawienia sa juz zapisane, po kilku sekundach bez klawisza dokumentacja powstaje sama.
Opcje pomijaja menu:
  --setup    zapytaj ponownie o ustawienia (jezyki, tlumaczenie, model) i utworz dokumentacje
  --no-open  utworz dokumentacje i nie otwieraj przegladarki
  --uninstall  usun to, co ten skrypt zainstalowal (kazda rzecz po osobnym potwierdzeniu)
Doxygen i Graphviz instaluje sam (Windows - winget, Linux - menedzer pakietow).
Ollame i model do tlumaczenia instaluje tylko po zgodzie uzytkownika; bez nich opisy zostaja w oryginale.
Wynik: html_<jezyk>/index.html obok tego pliku, ostrzezenia: doxygen_warnings_<jezyk>.log
Ustawienia: documentation_settings.json. Tlumaczenia: translations_<jezyk>.json - mozna je poprawiac
recznie, a model (lokalny, opisy nie wychodza z komputera) dostaje tylko opisy nowe i zmienione.
"""
import collections
import ctypes
import fnmatch
import http.client
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
import webbrowser
import zlib
from pathlib import Path

if os.name == "nt":
    import msvcrt
else:
    import fcntl
    import select
    import termios
    import tty

HERE = Path(__file__).resolve().parent
WINDOWS = os.name == "nt"

# co skanowac (pominiete te same katalogi co w .graphifyignore)
# kazdy mikrokontroler to osobna czesc - maja klasy o tych samych nazwach, a Doxygen by je pomieszal
SOURCES = {"STM32": "../02_STM32", "ESP32": "../01_ESP32/HMI_and_bluetooth"}
README = "../../README.md"   # strona glowna
FILE_PATTERNS = ("*.c", "*.cpp", "*.h", "*.hpp")
SKIP_DIRS = ("build", "Debug", "Release", "managed_components", "Components", "Drivers", "Middlewares",
             "languageServers-log", "testowe")
SKIP_FILES = "*kopia.*"
AUTO_START = 10   # po tylu sekundach bez klawisza menu samo zaczyna tworzyc dokumentacje

# kod: (nazwa w Doxygen, nazwa dla modelu i dla uzytkownika)
LANGUAGES = {
    "pl": ("Polish", "polski"), "en": ("English", "angielski"), "de": ("German", "niemiecki"),
    "fr": ("French", "francuski"), "es": ("Spanish", "hiszpanski"), "it": ("Italian", "wloski"),
    "cs": ("Czech", "czeski"), "sk": ("Slovak", "slowacki"), "uk": ("Ukrainian", "ukrainski"),
    "pt": ("Portuguese", "portugalski"), "nl": ("Dutch", "holenderski"), "sv": ("Swedish", "szwedzki"),
}
# od najlepszego: model, rozmiar do pobrania [GB], potrzebna pamiec karty graficznej [GB], opis
MODELS = (("gemma3:27b", 17, 22, "najlepsze tlumaczenie"),
          ("gemma3:12b", 8, 10, "dobre tlumaczenie"),
          ("gemma3:4b", 3, 4, "slabsze tlumaczenie, szybki"))
SETTINGS_FILE = HERE / "documentation_settings.json"
DEFAULTS = {"languages": ["pl", "en"], "translate": False, "model": "",
            "ollama_url": "http://127.0.0.1:11434", "ollama_path": "",
            "configured": False, "installed": []}   # co zainstalowal ten skrypt: "doxygen", "dot", "ollama", "model:<nazwa>"
SETTINGS = dict(DEFAULTS)
ERRORS = (RuntimeError, OSError, http.client.HTTPException, ValueError, KeyError, subprocess.CalledProcessError)

# Konfiguracja Doxygen; sciezki wzgledem katalogu tego pliku, reszta opcji = wartosci domyslne
DOXYFILE = r"""
PROJECT_BRIEF          = "Firmware STM32 + ESP32"
OUTPUT_DIRECTORY       = .
RECURSIVE              = YES
FULL_PATH_NAMES        = YES
STRIP_FROM_PATH        = ..

# 4 pliki ESP32 sa w CP1250, reszta UTF-8
INPUT_FILE_ENCODING    = *tasksFunctionsLeds.h=CP1250 *tasksFunctionsStorage.h=CP1250 \
                         *tasksFunctionsStorage.cpp=CP1250 *tasksFunctionsStepperMotor.h=CP1250

JAVADOC_AUTOBRIEF      = YES
QT_AUTOBRIEF           = YES
EXTRACT_ALL            = YES
EXTRACT_PRIVATE        = YES
EXTRACT_STATIC         = YES
SOURCE_BROWSER         = YES
MACRO_EXPANSION        = YES
EXPAND_ONLY_PREDEF     = YES
PREDEFINED             = __cplusplus
TAB_SIZE               = 4

GENERATE_HTML          = YES
GENERATE_LATEX         = NO
GENERATE_TREEVIEW      = YES
SEARCHENGINE           = YES

# grafy (Graphviz)
HTML_COLORSTYLE        = TOGGLE
MAX_DOT_GRAPH_DEPTH    = 3
CALL_GRAPH             = YES
CALLER_GRAPH           = YES
DOT_IMAGE_FORMAT       = svg
INTERACTIVE_SVG        = YES

QUIET                  = NO
WARN_IF_UNDOCUMENTED   = NO
"""

# program: (pakiet winget, katalog w Program Files); na Linuksie pakiety nazywaja sie doxygen i graphviz
PROGRAMS = {
    "doxygen": ("DimitriVanHeesch.Doxygen", "doxygen"),
    "dot": ("Graphviz.Graphviz", "Graphviz"),
    "ollama": ("Ollama.Ollama", "Ollama"),
}
LINUX_INSTALLERS = (
    ("apt-get", ["install", "-y"]),
    ("dnf", ["install", "-y"]),
    ("pacman", ["-S", "--needed", "--noconfirm"]),
    ("zypper", ["--non-interactive", "install"]),
)


# --- filtr komentarzy (Doxygen uruchamia ten plik z --filter dla kazdego pliku zrodlowego) ---

class Comment:
    """Linia opisu: prefix + text + suffix; kind rozdziela sasiednie opisy roznego rodzaju."""
    def __init__(self, prefix, text, suffix="", kind="", raw=False):
        self.prefix, self.text, self.suffix, self.kind, self.raw = prefix, text, suffix, kind, raw

    def render(self):
        # \\ @ < > # Doxygen wzialby za polecenia, HTML albo odnosniki
        text = self.text if self.raw else re.sub(r"([\\@<>#])", r"\\\1", self.text)
        if self.kind in ("block", "doxygen"):   # "*/" i "/" zaraz po gwiazdce zamknelyby komentarz
            text = text.replace("*/", "* /")
            text = " " + text if text.startswith("/") else text
        return self.prefix + text + self.suffix


def opens_block(line):
    """Czy w linii zaczyna sie /* bez konca; /* w napisie albo po // sie nie liczy."""
    line = re.sub(r'"(?:[^"\\]|\\.)*"', '""', line)
    line = re.sub(r"/\*.*?\*/", "", line)
    return "/*" in line.split("//")[0]


def read_source(path):
    data = Path(path).read_bytes()
    try:
        return data.decode("utf-8"), "utf-8"
    except UnicodeDecodeError:
        return data.decode("cp1250", "replace"), "cp1250"


def parse_comments(text, is_header):
    """Zwraca linie pliku; linie z opisem jako Comment (zwykle komentarze zamienione na Doxygen).

    *.h       : "kod; // opis" -> "kod; //!< opis", linia "// opis" -> "//! opis"
    *.h, *.c* : wieloliniowy blok /* ... */ od poczatku linii -> /*! ... */, pierwszy w pliku = opis pliku
    Liczba linii zostaje ta sama.
    """
    lines = re.split(r"\r?\n", text)
    in_block = False     # wewnatrz zamienianego bloku /*! */
    in_other = False     # wewnatrz bloku, ktory juz jest w formacie Doxygen albo ma zostac bez zmian
    doxygen = False      # in_other: blok /** albo /*!
    first_block = True   # pierwszy blok w pliku opisuje plik
    trailing = False     # poprzednia linia miala opis za kodem (nastepne "//" to jego ciag dalszy)

    for i, line in enumerate(lines):
        if in_block:
            end = "*/" in line
            body = re.sub(r"\*/.*$", "", line)
            body = re.sub(r"^\s*\*+", "", body)
            body = re.sub(r"[-=*]{4,}\s*$", "", body)
            lines[i] = Comment(" *", body, " */" if end else "", "block")
            in_block = not end
            continue
        if in_other:
            in_other = "*/" not in line
            m = re.match(r"(\s*\*(?!/) ?)(.*)$", line)
            if doxygen and in_other and m:
                lines[i] = Comment(m.group(1), m.group(2), "", "doxygen", raw=True)
            continue
        m = re.match(r"\ufeff?/\*(?![*!])(.*)$", line)
        if m and "*/" not in line:
            if first_block:
                lines[i] = "/*! \\file "
            else:
                lines[i] = Comment("/*! ", re.sub(r"^[-=*]+\s*$", "", m.group(1)), "", "block")
            first_block, in_block, trailing = False, True, False
            continue
        if opens_block(line):
            doxygen = bool(re.match(r"\s*/\*[*!]", line))
            first_block, in_other, trailing = False, True, False
            continue
        # przed opisem pliku moga byc tylko puste linie, // i #pragma / #ifndef / #define
        if i > 0 and re.match(r"\s*(#\s*include|[^#/\s])", line):
            first_block = False
        if not is_header:
            continue
        # zakomentowany kod to nie opis
        if re.match(r"\s*//\s*(#\s*(define|include|if|ifdef|ifndef|else|endif)\b|.*[;{}]\s*$)", line):
            trailing = False
            continue
        m = re.match(r"(\s*)//(?![/!])(.*)$", line)
        if m:
            lines[i] = Comment(m.group(1) + ("//!<" if trailing else "//!"), m.group(2), "",
                               "next" if trailing else "line")
            continue
        trailing = False
        if re.match(r"\s*#\s*(include|if|ifdef|ifndef|else|elif|endif|undef|pragma)\b", line):
            continue
        # "class X //: public Y" (wylaczone dziedziczenie) i "class X; // ..." (zapowiedz) to nie opis klasy
        if re.search(r"//\s*:", line) or re.match(r"\s*(class|struct)\s+\w+\s*;", line):
            continue
        m = re.match(r'((?:[^"/]|"(?:[^"\\]|\\.)*"|/(?!/))*[;,})\w"])(\s*)//(?![/!])(.*)$', line)
        if m and not opens_block(m.group(1)):   # "//" wewnatrz /* ... */ to nie osobny komentarz
            lines[i] = Comment(m.group(1) + m.group(2) + "//!<", m.group(3), "", "trailing")
            trailing = True
    return lines


# poczatek nowego akapitu, ktorego sie nie tlumaczy: punkt listy, polecenie Doxygen, [typ] albo [jednostka]
LEAD = re.compile(r"\s*(?:(?:[-*+]\s+|\d+[.)]\s+|[@\\](?:(?:param|retval)(?:\[[\w,]+\])?\s+\S+|\w+)\s*)"
                  r"(?:\[[^\]]{1,40}\]\s*)?|\[[^\]]{1,40}\]\s*)")
LABEL = re.compile(r"\s*[A-Z][\w ]{0,25}:(\s|$)")
# slowa i litery typowe tylko dla jednego jezyka; opis bez nich rozpoznaje dopiero model
LANGUAGE_MARKS = {code: re.compile(marks, re.I) for code, marks in {
    "pl": "[\u0105\u0107\u0119\u0142\u0144\u015b\u017a\u017c]|\\b(nie|jest|od|dla|przez|przy|tylko|oraz|albo|lub|gdy|czy|jako)\\b",
    "en": r"\b(the|is|are|of|and|for|this|with|from|by|when|if|not|which|should|used)\b",
    "de": "\u00df|\\b(der|das|und|ist|nicht|f\u00fcr|mit|wird|werden|auf|eine|einen|zur|beim|oder|wenn)\\b",
    "fr": r"\b(les|une|est|pour|avec|dans|sur|pas|sont|cette)\b",
    "es": "[\u00f1\u00bf]|\\b(el|los|las|una|para|por|cuando|esta)\\b",
    "it": r"\b(gli|della|sono|questa|viene|quando|nella)\b",
    "cs": "[\u011b\u0159\u016f]|\\b(nen\u00ed|nebo|kter\u00fd|p\u0159i|pouze)\\b",
    "sk": "[\u013e\u0155\u013a]|\\b(nie je|alebo|ktor\u00fd|iba)\\b",
    "uk": "[\u0400-\u04ff]",
    "pt": "[\u00e3\u00f5]|\\b(n\u00e3o|uma|quando|s\u00e3o)\\b",
    "nl": r"\b(het|een|voor|niet|wordt|deze)\b",
    "sv": r"\b(och|inte|som|att|f\u00f6r|\u00e4r)\b",
}.items()}


def paragraphs(lines):
    """Dzieli opisy na akapity (listy kolejnych Comment) - jednostki tlumaczenia."""
    group = []
    for item in lines:
        if not isinstance(item, Comment) or not re.search(r"\w", item.text):   # takze linie z samych gwiazdek
            if group:
                yield group
            group = []
            continue
        same = group and (item.kind == group[-1].kind or (group[-1].kind, item.kind) == ("trailing", "next"))
        if group and (not same or item.kind == "trailing" or LEAD.match(item.text) or LABEL.match(item.text)):
            yield group
            group = []
        group.append(item)
    if group:
        yield group


def paragraph_text(group):
    """Zwraca (fragment bez tlumaczenia, tekst akapitu w jednej linii)."""
    m = LEAD.match(group[0].text)
    lead = m.group(0) if m else re.match(r"\s*", group[0].text).group(0)
    words = [group[0].text[len(lead):], *(item.text for item in group[1:])]
    return lead, " ".join(" ".join(words).split())


# licencje maja znaczenie prawne tylko w oryginale; zakomentowany kod to nie opis
KEEP = re.compile(r"copyright|all rights reserved|permission is hereby granted|\"as is\"|without warranty"
                  r"|\)\s*\{|^\W*(else\s+)?(if|for|while|switch)\s*\(|^\W*else\s*\{|\bfor\s*\(;;\)\s*$|^#\s*(if|ifdef|ifndef|define|include|else|endif|pragma)\b|^[\w.>\[\]-]+\s*=[^=].*;$", re.I)


def needs_translation(text, language):
    """Nie: opis na pewno juz w tym jezyku, same nazwy i liczby, zakomentowany kod, licencja. Watpliwe rozstrzyga model."""
    if KEEP.search(text):
        return False
    if len(re.findall(r"\b[^\W\d_A-Z]{2,}\b", text)) < 2 or re.search(r"^//|\)\s*;|[;{}]$|^\w+ \w+ \*\w+[,)]", text):
        if not LANGUAGE_MARKS["pl"].search(text) and not LANGUAGE_MARKS["en"].search(text):
            return False
        if text.startswith("//"):
            return False
    return [code for code, marks in LANGUAGE_MARKS.items() if marks.search(text)] != [language]


def apply_translations(lines, translations):
    for group in paragraphs(lines):
        lead, text = paragraph_text(group)
        words = translations.get(text, "").split()
        if not words:
            continue
        # tyle samo linii co w oryginale - numery linii w dokumentacji musza sie zgadzac
        size, extra = divmod(len(words), len(group))
        start = 0
        for n, item in enumerate(group):
            stop = start + size + (n < extra)
            indent = lead if n == 0 else re.match(r"\s*", item.text).group(0)
            item.text = indent + " ".join(words[start:stop])
            start = stop


def translations_file(language):
    return HERE / f"translations_{language}.json"


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig")) if path.exists() else {}


def check_json_files():
    """Uszkodzony plik (np. brak przecinka po recznej poprawce) odklada jako .bad, zeby nie zatrzymal pracy."""
    for path in [SETTINGS_FILE, *HERE.glob("translations_*.json")]:
        try:
            data = load_json(path)
            if not isinstance(data, dict) or path != SETTINGS_FILE and not all(
                    isinstance(value, str) for value in data.values()):
                raise ValueError("nieprawidlowa zawartosc")
        except ValueError as error:
            bad = path.with_suffix(".bad")
            os.replace(path, bad)
            print(f"UWAGA: {path.name} jest uszkodzony ({error}). Odlozony jako {bad.name}: "
                  f"popraw go i zmien nazwe z powrotem na {path.name}.")


def save_json(path, data):
    temporary = path.with_suffix(".tmp")
    with open(temporary, "w", encoding="utf-8", newline="\n") as file:
        json.dump(data, file, ensure_ascii=False, indent=1, sort_keys=True)
        file.write("\n")
    os.replace(temporary, path)


def markdown_texts(line):
    """Dzieli linie Markdown na kawalki [(tekst, czy tlumaczyc)]; zlozone daja te sama linie."""
    if re.match(r"\s*\|?[\s:|-]+$", line) or re.match(r"\s*https?://\S+\s*$", line):
        return [(line, False)]
    if line.lstrip().startswith("|"):   # tabela - kazda komorka osobno
        return [piece for cell in re.split(r"(\|)", line)
                for piece in re.findall(r"^(\s*)(.*?)(\s*)$", cell)[0]
                for piece in [(piece, bool(re.search(r"[^\W\d_]{2}", re.sub(r"`[^`]*`", "", piece))))]]
    lead = re.match(r"\s*(?:#+\s*|[-*+]\s+|\d+[.)]\s+|>\s*)?", line).group(0)
    return [(lead, False), (line[len(lead):], bool(line[len(lead):].strip()))]


def read_readme():
    """README gotowe dla Doxygen: '#Tytul' -> '# Tytul', odnosniki do plikow spoza dokumentacji jako tekst."""
    path = HERE / README
    text = read_source(path)[0].lstrip("\ufeff") if path.exists() else "# Dokumentacja"
    text = re.sub(r"\[([^\]]+)\]\((?!https?:)[^)]+\)", r"\1", text)
    return re.sub(r"(?m)^(#+)(?=[^#\s])", r"\1 ", text).strip().splitlines()


def main_page(language):
    """Strona glowna: odnosniki i przetlumaczone README; w czesci STM32 / ESP32 - tylko odnosniki."""
    part, languages = os.environ.get("DOC_PART", ""), os.environ.get("DOC_LANGUAGES", "").split()
    up = "../" if part else ""
    links = [f'<a href="{up}{name.lower()}/index.html">{name}</a>' for name in SOURCES if name != part]
    links += [f'<a href="{up}../html_{code}/{part.lower() + "/" if part else ""}index.html">{code.upper()}</a>'
              for code in languages if code != language]
    if part:
        links.insert(0, '<a href="../index.html">README</a>')
        return [f"# {part}", "", " | ".join(links)]
    translations = load_json(translations_file(language))
    lines = ["".join(translations.get(text.strip(), text) if wanted else text for text, wanted in markdown_texts(line))
             for line in read_readme()]
    return [lines[0], "", "<b>" + " | ".join(links) + "</b>", "", *lines[1:]]


def filter_source(path, language):
    """Wypisuje plik z komentarzami w formacie Doxygen; plik zrodlowy bez zmian."""
    if path.lower().endswith(".md"):
        sys.stdout.buffer.write("\n".join(main_page(language)).encode("utf-8"))
        return
    text, encoding = read_source(path)
    lines = parse_comments(text, path.lower().endswith((".h", ".hpp")))
    apply_translations(lines, load_json(translations_file(language)))
    result = "\n".join(x.render() if isinstance(x, Comment) else x for x in lines)
    sys.stdout.buffer.write(result.encode(encoding, "replace"))


# --- postep ---

def show_progress(part, text, state={"step": -1}):
    """Pasek w jednej linii; gdy wynik idzie do pliku - nowa linia co 10%."""
    percent = int(100 * min(part, 1))
    if sys.stdout.isatty():
        width = shutil.get_terminal_size().columns - 1
        line = f"  [{'#' * (percent // 4):25}] {percent:3}%  {text}"
        print("\r" + line[:width].ljust(width), end="\n" if percent == 100 else "", flush=True)
    elif percent // 10 != state["step"]:
        print(f"  {percent:3}%  {text}", flush=True)
    state["step"] = -1 if percent == 100 else percent // 10


def doxygen_progress(line, count, files):
    """Zwraca (czesc calosci, opis) dla linii wypisanej przez Doxygen albo None; count - liczniki etapow."""
    m = re.match(r"(?:Finished running|Running) dot for graphs? (?:\d+-)?(\d+)/(\d+)", line)
    if m:
        return 0.55 + 0.4 * int(m.group(1)) / int(m.group(2)), f"grafy {m.group(1)}/{m.group(2)}"
    m = re.match(r"Patching output file (\d+)/(\d+)", line)
    if m:
        return 0.95 + 0.049 * int(m.group(1)) / int(m.group(2)), "wstawianie grafow"
    # etap: (poczatek, udzial, opis); liczba linii etapu oszacowana z liczby plikow
    for start, share, stage, total, text in ((0, 0.25, r"(Preprocessing|Parsing file|Reading) ", 2 * files, "czytanie kodu"),
                                             (0.25, 0.1, "Generating code for", files, "strony z kodem"),
                                             (0.35, 0.2, "Generating docs for", 4 * files, "strony z opisami")):
        if re.match(stage, line):
            count[text] = count.get(text, 0) + 1
            return start + share * min(count[text] / max(total, 1), 1), text
    return None


# --- tlumaczenie (Ollama) ---

PROMPT = """You translate source-code comments of a car radio firmware (STM32 + ESP32, C/C++) into {language}.
The input may be in any language, most often Polish or English, sometimes a mix. Polish may be written without diacritics.
Answer with JSON: "source" = language of the input, "translation" = the {language} translation.
Rules:
- If the input is already {language}, repeat it unchanged.
- Translate everything, do not shorten, do not explain, do not add anything.
- Keep identifiers, file names, macros, numbers, units, codes such as S4b2 and symbols (->, >=, [ms]) exactly as they are.
- Keep true, false, NULL, todo, field names and function calls exactly as they are.
- Use concise technical style and the usual vocabulary of embedded programmers, with correct spelling and diacritics."""
# polski = angielski
GLOSSARY = """
Glossary: \u0142\u0105cze = link, ramka = frame, kolejka = queue, przerwanie = interrupt, wysy\u0142ka = transmission, \
odbi\u00f3r = reception, bramka = gate, pod\u015bwietlenie = backlight, g\u0142o\u015bno\u015b\u0107 = volume (sound), wolumin = volume (disk, FAT), rezonator kwarcowy = crystal, stan ustalony = steady state, uk\u0142ad = chip, \
stos = stack, sterta = heap, w\u0119ze\u0142 = node, pendrive = USB flash drive, z rz\u0119du = in a row, katalog = directory, po\u0142owa (bufora) = half, zagrany = played, \
wska\u017anik na = pointer to, przestarza\u0142e = deprecated, eliminacja drga\u0144 styk\u00f3w = debounce, task = task, \
no\u015bnik = media, zdj\u0119cie (stanu) = removing, potok = pipe, tick = tick."""


# bez systemowego proxy - opisy nie moga wyjsc z komputera
LOCAL = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def ollama(path, data=None, timeout=300):
    body = None if data is None else json.dumps(data).encode("utf-8")
    request = urllib.request.Request(SETTINGS["ollama_url"] + path, body, {"Content-Type": "application/json"})
    for attempt in range(4):
        try:
            with LOCAL.open(request, timeout=timeout) as response:
                return json.load(response)
        except urllib.error.HTTPError as error:
            # 5xx bywa chwilowe, np. gdy pamiec karty graficznej zajmuje jeszcze inny program
            if error.code < 500 or attempt == 3:
                raise RuntimeError(f"Ollama: {error.read().decode('utf-8', 'replace').strip() or error}")
            time.sleep(5)


def start_ollama():
    """Uruchamia serwer (po swiezej instalacji moze juz dzialac - wtedy None)."""
    try:
        ollama("/api/version", timeout=3)
        return None
    except OSError:
        pass
    server = subprocess.Popen(["ollama", "serve"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(30):
        time.sleep(1)
        try:
            ollama("/api/version", timeout=3)
            return server
        except OSError:
            pass
    server.terminate()
    raise RuntimeError("serwer Ollama nie wystartowal")


def identifiers(text):
    """Nazwy z kodu, fragmenty `...`, adresy i liczby, ktore musza przetrwac tlumaczenie."""
    return set(re.findall(r"`[^`]+`|https?://[^\s)]+|\d+", text)) | set(re.findall(r"\b(?:\w*_\w+|[a-z]+[A-Z]\w*|\w+(?=(?:\.\.\.)?\(\))|true|false|NULL|nullptr)\b|(?<=\w\.)[a-z]\w+\b", text))


def other_language(text, language):
    """Tekst ma slowa typowe dla innego jezyka, a zadnych dla podanego."""
    return not LANGUAGE_MARKS[language].search(text) and any(m.search(text) for m in LANGUAGE_MARKS.values())


def acceptable(text, answer, language):
    """Odrzuca tlumaczenie puste, zbyt krotkie lub dlugie, w zlym jezyku, bez nazw z kodu albo z nazwami zmyslonymi."""
    invented = re.findall(r"\w*_\w+|\b[a-z]+[A-Z]\w*|\b[A-Za-z]+\d+\b|\d\d+", answer)
    low_text, low_answer = text.lower(), answer.lower()   # "esp32" zapisane jako "ESP32" to nie blad
    return bool(answer and len(text) < 3 * len(answer) and len(answer) < 2 * len(text) + 40
                and all(name.lower() in low_answer for name in identifiers(text))
                and all(name.lower() in low_text for name in invented)
                and not any(mark in answer and mark not in text for mark in ("/*", "?", "newlib")) and text.count("**") == answer.count("**")
                and not other_language(answer, language))


def translate(text, language):
    """Tlumaczenie albo None, gdy zadna z trzech prob nie dala poprawnego."""
    system = PROMPT.format(language=LANGUAGES[language][0]) + (GLOSSARY if language in ("pl", "en") else "")
    for attempt in range(3):
        if attempt == 1:
            system += f"\n- The input is one comment, maybe cut off in the middle. Translate its words into {LANGUAGES[language][0]}; never invent code."
        if attempt == 1 and identifiers(text):
            system += "\n- The output must contain these names unchanged: " + ", ".join(sorted(identifiers(text)))
        answer = ollama("/api/chat", {
            "model": SETTINGS["model"], "stream": False, "format": {
                "type": "object", "required": ["source", "translation"], "properties": {
                    "source": {"type": "string", "enum": [name for name, _ in LANGUAGES.values()] + ["mixed", "other"]},
                    "translation": {"type": "string"}}},
            "options": {"temperature": 0.3 * attempt, "seed": attempt, "num_ctx": 4096,
                        "num_predict": 100 + len(text)},   # zapetlony model ma sie zatrzymac
            "messages": [{"role": "system", "content": system}, {"role": "user", "content":
                         (f"Translate this comment into {LANGUAGES[language][0]}: " if attempt else "") + text}],
        })["message"]["content"]
        try:
            answer = json.loads(answer)
        except ValueError:   # ucieta odpowiedz
            continue
        if answer["source"] == LANGUAGES[language][0] and not other_language(text, language):
            return text   # juz w tym jezyku - zostaje dokladnie tak, jak napisal autor
        answer = " ".join(answer["translation"].split())
        if acceptable(text, answer, language):
            return answer
    return None


def source_files(part=None):
    for source in ([SOURCES[part]] if part else SOURCES.values()):
        for folder, dirs, files in os.walk(HERE / source):
            dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
            for name in sorted(files):
                if any(fnmatch.fnmatch(name, p) for p in FILE_PATTERNS) and not fnmatch.fnmatch(name, SKIP_FILES):
                    yield Path(folder) / name


def texts_to_translate(language):
    """Zwraca {opis: nazwa pliku, w ktorym wystepuje}."""
    texts = {}
    readme = read_readme()
    # jezyk README: ten, ktorego typowych slow jest najwiecej
    native = max(LANGUAGE_MARKS, key=lambda code: len(LANGUAGE_MARKS[code].findall("\n".join(readme))))
    for line in readme:
        for text, wanted in markdown_texts(line):
            text = text.strip()
            # z README w innym jezyku takze krotkie naglowki i pola tabel: "Funkcje", "BUT3 krotko"
            if wanted and (needs_translation(text, language) or native != language and re.search(r"\b[^\W\d_][^\W\d_A-Z]{3,}\b", text)
                           and len(text.split()) < 5 and not KEEP.search(text)):
                texts.setdefault(text, Path(README).name)
    for path in source_files():
        text, _ = read_source(path)
        for group in paragraphs(parse_comments(text, path.suffix.lower() in (".h", ".hpp"))):
            text = paragraph_text(group)[1]
            if needs_translation(text, language):
                texts.setdefault(text, path.name)
    return texts


def update_translations(language):
    name = LANGUAGES[language][1]
    translations = load_json(translations_file(language))
    found = texts_to_translate(language)
    todo = [text for text in found if text not in translations]
    review = HERE / f"translations_review_{language}.txt"
    if review.exists():
        review.unlink()
    if not todo:
        print(f"Tlumaczenia ({name}) aktualne.")
        return
    print(f"Tlumaczenie ({name}): {len(todo)} opisow. Ctrl+C przerywa tlumaczenie, gotowe zostaja.\n"
          "  wczytywanie modelu...", flush=True)
    start, failed, broken = time.time(), [], 0
    try:
        for n, text in enumerate(todo, 1):
            try:
                answer, broken = translate(text, language), 0
            except (OSError, http.client.HTTPException):   # brak odpowiedzi na czas
                answer, broken = None, broken + 1
                if broken == 3:
                    raise
            if answer:
                translations[text] = answer
            else:
                failed.append(text)
            if n % 20 == 0:
                save_json(translations_file(language), translations)
            left = (time.time() - start) / n * (len(todo) - n) / 60
            show_progress(n / len(todo), f"opis {n}/{len(todo)}, zostalo ok. {left:.0f} min")
        print(f"Przetlumaczone: {len(todo) - len(failed)}, zostaje w oryginale: {len(failed)}")
    except KeyboardInterrupt:
        print("\nTlumaczenie przerwane - dokumentacja powstanie z tego, co juz jest przetlumaczone.")
    except ERRORS as error:
        print(f"\nBlad tlumaczenia: {error}\nDokumentacja powstanie z tego, co juz jest przetlumaczone.")
    finally:
        try:
            save_json(translations_file(language), translations)
        except OSError as error:
            print(f"\nNie mozna zapisac tlumaczen: {error}")
        if failed:
            review.write_text("\n\n".join(f"{found[text]}:\n{text}" for text in failed) + "\n", encoding="utf-8")
            print(f"Opisy nieprzetlumaczone: {review.name} - mozna je dopisac w {translations_file(language).name}")


# --- ustawienia ---

def ask(question, default=""):
    """Odpowiedz uzytkownika; bez klawiatury (uruchomienie z innego programu) - wartosc domyslna."""
    try:
        return (input(question).strip() if sys.stdin and sys.stdin.isatty() else "") or default
    except EOFError:
        print()
        return default


def read_key(timeout=None):
    """Nacisniety klawisz: "up", "down", "enter", "esc" albo znak; None, gdy minal czas [s]."""
    if WINDOWS:
        end = None if timeout is None else time.monotonic() + timeout
        while end is not None and not msvcrt.kbhit():
            if time.monotonic() >= end:
                return None
            time.sleep(0.03)
        key = msvcrt.getwch()
        if key == "\x03":
            raise KeyboardInterrupt
        if key in "\x00\xe0":   # klawisz specjalny - drugi znak mowi ktory
            return {"H": "up", "P": "down"}.get(msvcrt.getwch(), "")
    else:
        fd = sys.stdin.fileno()
        saved = termios.tcgetattr(fd)
        try:
            tty.setcbreak(fd)
            if not select.select([fd], [], [], timeout)[0]:
                return None
            data = os.read(fd, 1)
            if not data:
                raise KeyboardInterrupt   # zamkniety terminal
            if data == b"\x1b" and select.select([fd], [], [], 0.05)[0]:
                data = os.read(fd, 2)
                return {b"A": "up", b"B": "down"}.get(data[1:], "")
            key = data.decode("latin-1")
        finally:
            termios.tcsetattr(fd, termios.TCSADRAIN, saved)
    return {"\r": "enter", "\n": "enter", "\x1b": "esc"}.get(key, key.lower())


def prepare_screen():
    """Wlacza sterowanie kursorem i kasuje klawisze nacisniete wczesniej; False = terminal bez sterowania."""
    if not (sys.stdin and sys.stdin.isatty() and sys.stdout.isatty()) or os.environ.get("TERM") == "dumb":
        return False
    if WINDOWS:
        console, mode = ctypes.windll.kernel32, ctypes.c_ulong()
        handle = ctypes.c_void_p(console.GetStdHandle(-11))
        if not console.GetConsoleMode(handle, ctypes.byref(mode)) or not console.SetConsoleMode(handle, mode.value | 4):
            return False
        while msvcrt.kbhit():
            msvcrt.getwch()
    else:
        termios.tcflush(sys.stdin.fileno(), termios.TCIFLUSH)
    return True


def menu(title, options, selected=0, marked=None, timeout=None):
    """Wybor klawiszami. Zwraca numer pozycji, a przy podanym marked (zbior) - zbior zaznaczonych; Esc = None.

    Po timeout sekundach bez klawisza wybiera pozycje selected. Bez klawiatury zwraca wartosc poczatkowa.
    """
    many = marked is not None
    marked = set(marked or ())
    print("\n" + title)
    if not prepare_screen():
        for n, option in enumerate(options, 1):
            print(f"  {n}. {option}")
        default = ",".join(str(n + 1) for n in sorted(marked)) if many else str(selected + 1)
        numbers = [int(x) - 1 for x in re.findall(r"\d+", ask(f"Numer{'y po przecinku' if many else ''} [{default}]: ", default))]
        numbers = [n for n in numbers if 0 <= n < len(options)]
        return set(numbers) if many else numbers[0] if numbers else None
    help_text = ("strzalki = ruch, spacja = zaznacz, a = wszystko, Enter = dalej, Esc = wroc" if many
                 else "strzalki = ruch, Enter = wybierz, Esc = wroc")
    end = None if timeout is None else time.monotonic() + timeout
    drawn = False
    while True:
        width = shutil.get_terminal_size().columns - 1
        lines = []
        for n, option in enumerate(options):
            box = ("[x] " if n in marked else "[ ] ") if many else ""
            line = f"{'>' if n == selected else ' '} {box}{option}"[:width]
            lines.append(f"\x1b[7m{line}\x1b[0m" if n == selected else line)
        left = None if end is None else max(0, end - time.monotonic())
        lines.append((help_text if left is None else f"Start za {left:.0f} s, dowolny klawisz zatrzymuje. {help_text}")[:width])
        print((f"\x1b[{len(lines)}A" if drawn else "") + "\n".join("\r\x1b[K" + x for x in lines), flush=True)
        drawn = True
        key = read_key(None if left is None else min(left, 1))
        if key is None:
            if time.monotonic() >= end:
                return selected
            continue
        end = None
        if key in ("up", "down"):
            selected = (selected + (1 if key == "down" else -1)) % len(options)
        elif key == "esc":
            return None
        elif key == "enter":
            return marked if many else selected
        elif many and key == " ":
            marked ^= {selected}
        elif many and key == "a":
            marked = set() if len(marked) == len(options) else set(range(len(options)))
        elif key in "123456789" and key and int(key) <= len(options):
            selected = int(key) - 1   # cyfra tylko przesuwa, zatwierdza Enter


def agree(question):
    return menu(question, ["Nie", "Tak"]) == 1


def ram_gb():
    if WINDOWS:
        class Status(ctypes.Structure):
            _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
                (name, ctypes.c_ulonglong) for name in ("total", "free", "page", "page_free", "virtual",
                                                        "virtual_free", "extended")]
        status = Status(length=ctypes.sizeof(Status))
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
        return status.total / 2**30
    return os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES") / 2**30


def graphics_card():
    """Zwraca (nazwa, pamiec w GB) karty z najwieksza wlasna pamiecia; ("", 0), gdy nie znaleziono."""
    cards = [("", 0)]
    try:   # NVIDIA, Windows i Linux
        result = subprocess.run(["nvidia-smi", "--query-gpu=name,memory.total", "--format=csv,noheader,nounits"],
                                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True, timeout=20)
        for line in result.stdout.splitlines():
            name, _, memory = line.rpartition(",")
            if memory.strip().isdigit():
                cards.append((name.strip(), int(memory) / 1024))
    except (OSError, subprocess.TimeoutExpired):
        pass
    if len(cards) == 1 and WINDOWS:   # inne karty: rejestr sterownikow
        import winreg
        drivers = r"SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}"
        for number in range(16):
            try:
                with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, rf"{drivers}\{number:04d}") as key:
                    memory = winreg.QueryValueEx(key, "HardwareInformation.qwMemorySize")[0]
                    cards.append((winreg.QueryValueEx(key, "DriverDesc")[0], memory / 2**30))
            except OSError:
                continue
    elif len(cards) == 1:   # Linux, AMD
        for path in Path("/sys/class/drm").glob("card*/device/mem_info_vram_total"):
            cards.append(("AMD", int(path.read_text()) / 2**30))
    return max(cards, key=lambda card: card[1])


def recommend_model():
    """Wypisuje sprzet i zwraca najlepszy model, ktory sie na nim uruchomi ("" = zaden)."""
    (card, vram), ram = graphics_card(), ram_gb()
    print(f"Ten komputer: RAM {ram:.0f} GB, karta graficzna: " + (f"{card}, {vram:.0f} GB" if card else "brak lub nieznana"))
    for model, _, needed, _ in MODELS:
        if vram >= needed:
            return model
    # bez odpowiedniej karty liczy procesor: tylko najmniejszy model i kilka razy wolniej
    if ram >= 8:
        print("Karta za slaba lub nieznana - model bedzie liczyl procesor, tlumaczenie potrwa dlugo.")
        return MODELS[-1][0]
    print("Za malo pamieci na lokalne tlumaczenie.")
    return ""


def setup():
    """Pyta o jezyki, tlumaczenie i model; zapisuje documentation_settings.json. False = uzytkownik zrezygnowal."""
    codes = list(LANGUAGES)
    chosen = menu("Jezyki dokumentacji:", [f"{code} - {name}" for code, (_, name) in LANGUAGES.items()],
                  marked={codes.index(code) for code in SETTINGS["languages"]})
    if not chosen:
        print("Bez zmian w ustawieniach.")
        return False
    # kolejnosc ma znaczenie: bez tlumaczenia powstaje tylko pierwszy jezyk
    chosen = [codes[n] for n in sorted(chosen)]
    languages = [x for x in SETTINGS["languages"] if x in chosen]
    languages += [x for x in chosen if x not in languages]

    print("\nOpisy w kodzie sa po polsku i angielsku. Przetlumaczyc je moze program Ollama: dziala lokalnie,")
    print("opisy nie wychodza z komputera. Pierwszy raz trwa to 20-40 minut na dobrej karcie graficznej,")
    print("potem tlumaczone sa tylko zmiany. Bez tlumaczenia powstaje jedna wersja, z opisami w oryginale.")
    recommended = recommend_model()
    names = [model for model, *_ in MODELS]
    options = ["Bez tlumaczenia"]
    options += [f"{model}: {note}, {size} GB do pobrania, karta od {needed} GB"
                + ("   <- zalecany" if model == recommended else "") for model, size, needed, note in MODELS]
    if SETTINGS["model"] and SETTINGS["model"] not in names:
        names.append(SETTINGS["model"])
        options.append(SETTINGS["model"])
    options.append("inny model - wpisz nazwe z ollama.com")
    choice = menu("Tlumaczenie opisow:", options,
                  names.index(SETTINGS["model"]) + 1 if SETTINGS["translate"] and SETTINGS["model"] else 0)
    model = ""
    if choice is not None and choice > len(names):
        model = ask("Nazwa modelu, Enter = wroc: ")
    elif choice:
        model = names[choice - 1]
    if choice is None or choice and not model:
        print("Bez zmian w ustawieniach.")
        return False
    SETTINGS["languages"], SETTINGS["translate"] = languages, bool(model)
    if model:
        previous, SETTINGS["model"] = SETTINGS["model"], model if ":" in model else model + ":latest"
        ready = [translations_file(code) for code in LANGUAGES if translations_file(code).exists()]
        if ready and previous != SETTINGS["model"] and agree(
                "Zmiana modelu: przetlumaczyc wszystko od nowa (obecne tlumaczenia zostana w plikach .bak)?"):
            for path in ready:
                os.replace(path, path.with_suffix(".bak"))
    if not (sys.stdin and sys.stdin.isatty()):
        return True   # nikt nie odpowiadal - zapytac nastepnym razem
    SETTINGS["configured"] = True
    save_json(SETTINGS_FILE, SETTINGS)
    print(f"Ustawienia zapisane: {SETTINGS_FILE.name}")
    return True


def find_ollama(folder=""):
    """Szuka programu ollama w PATH, w podanym katalogu i w typowych miejscach; znaleziony dopisuje do PATH."""
    home = Path.home()
    folders = [Path(folder).expanduser()] if folder else []
    folders += [home / ".local/bin", home / "ollama/bin", home / "ollama", Path("/usr/local/bin"),
                Path("/opt/ollama/bin"), Path("/opt/ollama"), Path("/snap/bin")]
    for place in folders:
        place = place.parent if place.is_file() else place   # podano sam program zamiast katalogu
        if shutil.which("ollama"):
            break
        if shutil.which("ollama", path=str(place)) or shutil.which("ollama", path=str(place / "bin")):
            os.environ["PATH"] += os.pathsep + str(place) + os.pathsep + str(place / "bin")
    return shutil.which("ollama")


def remember(item, present=True):
    """Zapisuje, co skrypt zainstalowal - tylko to moze potem odinstalowac."""
    SETTINGS["installed"] = [x for x in SETTINGS["installed"] if x != item] + ([item] if present else [])
    save_json(SETTINGS_FILE, SETTINGS)


def prepare_ollama():
    """Zwraca (czy mozna tlumaczyc, proces serwera do zamkniecia); instaluje tylko po zgodzie."""
    try:
        ollama("/api/version", timeout=3)
        server = None
    except OSError:
        if not find_ollama(SETTINGS["ollama_path"]):
            print("Nie znaleziono programu Ollama.")
            folder = ask("Jesli juz go masz (np. na innym dysku), podaj katalog, Enter = nie mam: ").strip("\"'")
            if folder and find_ollama(folder):
                SETTINGS["ollama_path"] = folder
                save_json(SETTINGS_FILE, SETTINGS)
            elif not agree("Zainstalowac Ollame (ponad 1 GB" + (")?" if WINDOWS else "; jej instalator moze dodac sterownik NVIDIA)?")):
                return False, None
            else:
                install("ollama")
        server = start_ollama()
    try:
        return choose_model(), server
    except BaseException:
        if server:
            server.terminate()
        raise


def choose_model():
    """Zwraca True, gdy model z ustawien jest gotowy; pobiera go tylko po zgodzie."""
    installed = [m["name"] for m in ollama("/api/tags")["models"]]
    if installed and SETTINGS["model"] not in installed:
        print("Modele, ktore juz masz: " + ", ".join(installed))
        choice = ask(f"Podaj nazwe, zeby uzyc jednego z nich, Enter = {SETTINGS['model']}: ", SETTINGS["model"])
        if choice in installed:
            SETTINGS["model"] = choice
            save_json(SETTINGS_FILE, SETTINGS)
    model = SETTINGS["model"]
    if model not in installed:
        size = next((size for name, size, _, _ in MODELS if name == model), 0)
        free = shutil.disk_usage(str(Path.home())).free / 2**30
        if size > free:
            print(f"Uwaga: na dysku z katalogiem domowym jest tylko {free:.0f} GB wolnego miejsca.")
        if not agree(f"Brak modelu {model} ({f'ok. {size} GB' if size else 'rozmiar: ollama.com'}). Pobrac?"):
            return False
        subprocess.run(["ollama", "pull", model], check=True)
        remember("model:" + model)
    return True


# --- instalacja programow i generowanie ---

def as_root(command):
    """Linux: bez terminala (dwuklik) sudo nie ma jak zapytac o haslo - wtedy okienko pkexec."""
    if os.geteuid() == 0:
        return command
    return ["sudo" if sys.stdin.isatty() or not shutil.which("pkexec") else "pkexec", *command]


def install_linux_package(package):
    found = next(((n, a) for n, a in LINUX_INSTALLERS if shutil.which(n)), None)
    if not found:
        raise RuntimeError(f"nieznany menedzer pakietow - zainstaluj recznie: {package}")
    if found[0] == "apt-get":   # swiezy system nie ma jeszcze listy pakietow
        subprocess.run(as_root(["apt-get", "update", "-q"]))
    subprocess.run(as_root([found[0], *found[1], package]))


def install(program):
    """Instaluje program i zapisuje to w ustawieniach."""
    print(f"Brak programu {program} - instalacja", flush=True)
    if WINDOWS:
        package = PROGRAMS[program][0]
        if not shutil.which("winget"):
            raise RuntimeError(f"brak winget - zainstaluj recznie: {package}")
        subprocess.run(["winget", "install", "--id", package, "--exact", "--source", "winget",
                        "--accept-package-agreements", "--accept-source-agreements"])
    elif program == "ollama":   # nie ma jej w repozytoriach dystrybucji - oficjalny instalator
        for tool in ("curl", "zstd"):   # wymaga ich instalator Ollamy
            if not shutil.which(tool):
                install_linux_package(tool)
                remember("package:" + tool)
        subprocess.run("curl -fsSL https://ollama.com/install.sh | sh", shell=True)
    else:
        install_linux_package("graphviz" if program == "dot" else program)
    if not shutil.which(program):
        raise RuntimeError(f"po instalacji nadal nie znaleziono programu {program}")
    remember(program)


def remove_linux_package(package):
    found = next((n for n, _ in LINUX_INSTALLERS if shutil.which(n)), None)
    if not found:
        raise RuntimeError(f"nieznany menedzer pakietow - usun recznie: {package}")
    remove = {"pacman": ["-Rs", "--noconfirm"], "zypper": ["--non-interactive", "remove"]}
    return as_root([found, *remove.get(found, ["remove", "-y"]), package])


def uninstall_program(program):
    """Zwraca True, gdy programu juz nie ma."""
    if WINDOWS:
        commands = [["winget", "uninstall", "--id", PROGRAMS[program][0], "--exact", "--source", "winget"]]
    elif program.startswith("package:"):
        commands = [remove_linux_package(program[len("package:"):])]
    elif program == "ollama":   # kroki z dokumentacji Ollama; modele uzytkownika w ~/.ollama zostaja
        binary = Path(shutil.which("ollama") or "/usr/local/bin/ollama")
        commands = [as_root(["systemctl", "disable", "--now", "ollama"])] if shutil.which("systemctl") else []
        commands += [as_root(c) for c in (
            ["rm", "-f", "/etc/systemd/system/ollama.service", str(binary)],
            ["rm", "-rf", str(binary.parent.parent / "lib" / "ollama")])]
    else:
        commands = [remove_linux_package("graphviz" if program == "dot" else program)]
    for command in commands:
        print(" ".join(command), flush=True)
        subprocess.run(command)
    data = Path("/usr/share/ollama")
    if program == "ollama" and not WINDOWS and data.exists() and agree(f"Usunac tez modele i konto uslugi Ollama ({data})?"):
        for command in (["rm", "-rf", str(data)], ["userdel", "ollama"], ["groupdel", "ollama"]):
            subprocess.run(as_root(command), stderr=subprocess.DEVNULL)
    # Windows: niektore programy (Graphviz) koncza usuwanie w tle, chwile po winget
    for _ in range(30 if WINDOWS else 0):
        if not shutil.which(program):
            break
        time.sleep(1)
    return not shutil.which(program.replace("package:", ""))


def remove_model(model):
    if not find_ollama(SETTINGS["ollama_path"]):
        raise RuntimeError("nie ma programu Ollama; modele leza w katalogu .ollama/models w katalogu domowym")
    server = start_ollama()
    try:
        subprocess.run(["ollama", "rm", model])
        return model not in [m["name"] for m in ollama("/api/tags")["models"]]
    finally:
        if server:
            server.terminate()


def uninstall():
    """Usuwa zaznaczone rzeczy: zainstalowane przez skrypt i wygenerowane pliki."""
    names = {"doxygen": "program Doxygen", "dot": "program Graphviz", "ollama": "program Ollama"}
    # najpierw modele (usuwa je Ollama), potem programy
    items = sorted(SETTINGS["installed"], key=lambda x: not x.startswith("model:"))
    options = [names.get(x, x.replace("model:", "model jezykowy ").replace("package:", "pakiet ")) for x in items]
    files = []
    for name, found in (("dokumentacja", [*HERE.glob("html_*"), *HERE.glob("doxygen_warnings_*.log")]),
                        ("gotowe tlumaczenia, takze poprawione recznie", list(HERE.glob("translations_*"))),
                        ("zapisane ustawienia", [x for x in [SETTINGS_FILE] if x.exists()])):
        if found:
            files.append(found)
            options.append(name + ": " + ", ".join(x.name for x in found))
    if not options:
        print("Nie ma nic do usuniecia.")
        return
    chosen = menu("Co usunac? (programy i modele: tylko zainstalowane przez ten skrypt)", options, marked=())
    if not chosen:
        print("Nic nie usunieto.")
        return
    if not agree("Na pewno usunac?\n" + "\n".join("  - " + options[n] for n in sorted(chosen))):
        print("Nic nie usunieto.")
        return
    removed_packages = False
    for n in sorted(chosen):
        name = options[n]
        try:
            if n < len(items):
                item = items[n]
                removed = remove_model(item[len("model:"):]) if item.startswith("model:") else uninstall_program(item)
                removed_packages |= removed and not item.startswith("model:") and item != "ollama"
            elif files[n - len(items)] == [SETTINGS_FILE]:
                # ustawienia pamietaja, co jest jeszcze do odinstalowania
                removed = not SETTINGS["installed"]
                if removed:
                    SETTINGS_FILE.unlink()
                    SETTINGS.update(DEFAULTS)
                else:
                    print("Ustawienia zostaja, dopoki sa programy lub modele do usuniecia.")
            else:
                for path in files[n - len(items)]:
                    shutil.rmtree(path) if path.is_dir() else path.unlink()
                removed = True
        except ERRORS as error:
            print(f"Blad: {error}")
            removed = False
        print(f"{name}: " + ("usuniete" if removed else "NIE usuniete"), flush=True)
        if n < len(items) and (removed or agree(f"Usunac {name} z tej listy (program juz o nim nie przypomni)?")):
            remember(items[n], present=False)
    if not WINDOWS and removed_packages and shutil.which("apt-get") and agree("Usunac tez biblioteki, ktorych nic juz nie uzywa (apt autoremove)?"):
        subprocess.run(as_root(["apt-get", "autoremove"]))   # bez -y: apt pokaze liste i sam zapyta


def run_doxygen(suffix, languages, part=None):
    """Jedna czesc dokumentacji: STM32, ESP32 albo (part=None) strona glowna z README."""
    output = f"html_{suffix}.new" + (f"/{part.lower()}" if part else "")
    # Python wolany sama nazwa: cmd.exe zle znosi cudzyslowy na poczatku polecenia filtra
    # wykluczenia od katalogu zrodel: projekt moze sam lezec w katalogu o nazwie np. "build"
    root = os.path.abspath(HERE / SOURCES[part]).replace("\\", "/") if part else ""
    skipped = " ".join(f'"{root}/{d}/*" "{root}/*/{d}/*"' for d in SKIP_DIRS) if part else ""
    if part and not any(source_files(part)):
        raise RuntimeError(f"nie ma plikow zrodlowych w {root}")
    config = DOXYFILE + f"""
PROJECT_NAME = "Mustang Radio{' - ' + part if part else ''}"
INPUT = {README} {SOURCES[part] if part else ""}
USE_MDFILE_AS_MAINPAGE = {README}
FILE_PATTERNS = {" ".join(FILE_PATTERNS)}
EXCLUDE_PATTERNS = {skipped} "{SKIP_FILES}"
OUTPUT_LANGUAGE = {LANGUAGES[suffix][0]}
HTML_OUTPUT = {output}
HAVE_DOT = {"YES" if shutil.which("dot") else "NO"}
WARN_LOGFILE = doxygen_warnings_{suffix}{"_" + part.lower() if part else ""}.log
INPUT_FILTER = "{Path(sys.executable).name} {Path(__file__).name} --filter {suffix}"
"""
    environment = dict(os.environ, DOC_PART=part or "", DOC_LANGUAGES=" ".join(languages))
    doxygen = subprocess.Popen(["doxygen", "-"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, env=environment)
    doxygen.stdin.write(config.encode("utf-8"))
    doxygen.stdin.close()
    files, count, done, last = len(list(source_files(part))), {}, 0, collections.deque(maxlen=15)
    for line in doxygen.stdout:
        line = line.decode("utf-8", "replace").rstrip()
        last.append(line)
        progress = doxygen_progress(line, count, files)
        if part and progress and progress[0] >= done:
            done = progress[0]
            show_progress(*progress)
    index = HERE / output / "index.html"
    if doxygen.wait() != 0 or not index.exists():
        print("\n" + "\n".join(last))
        raise RuntimeError(f"dokumentacja {output} nie powstala")
    if part:
        show_progress(1, "gotowe")
    return index


def generate(suffix, languages):
    """Tworzy dokumentacje w jednym jezyku; zwraca sciezke do strony glownej."""
    new, final, old = (HERE / f"html_{suffix}{ending}" for ending in (".new", "", ".old"))
    for folder in (new, old):
        if folder.exists():
            shutil.rmtree(folder)
    new.mkdir()
    run_doxygen(suffix, languages)
    for part in SOURCES:
        print(f"Generowanie dokumentacji ({LANGUAGES[suffix][1]}, {part})", flush=True)
        run_doxygen(suffix, languages, part)
    for file in [*new.rglob("*.map"), *new.rglob("*.md5")]:   # pliki robocze Doxygen, strony ich nie uzywaja
        file.unlink()
    # poprzednia wersja znika dopiero, gdy nowa jest gotowa
    try:
        if final.exists():
            os.replace(final, old)
        os.replace(new, final)
    except OSError:
        raise RuntimeError(f"nie mozna podmienic {final.name} - zamknij programy, ktore go uzywaja. "
                           f"Nowa dokumentacja jest w {new.name}")
    shutil.rmtree(old, ignore_errors=True)
    return final / "index.html"


def open_terminal():
    """Linux: dwuklik czesto uruchamia skrypt bez okna - wtedy otwiera go jeszcze raz w terminalu."""
    if (WINDOWS or "--in-terminal" in sys.argv or sys.stdin and sys.stdin.isatty() or sys.stdout.isatty()
            or "--no-open" in sys.argv or not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY"))):
        return False
    for terminal, option in (("x-terminal-emulator", "-e"), ("gnome-terminal", "--"), ("konsole", "-e"),
                             ("xfce4-terminal", "-x"), ("xterm", "-e")):
        if shutil.which(terminal):
            subprocess.Popen([terminal, option, sys.executable, str(HERE / Path(__file__).name), "--in-terminal",
                              *sys.argv[1:]])
            return True
    return False


def prepare():
    """Katalog pracy, PATH i zapisane ustawienia."""
    os.chdir(HERE)
    path = [os.environ.get("PATH", "")]
    if WINDOWS:
        # programy moga byc zainstalowane, ale nie dopisane do PATH (Graphviz domyslnie nie dopisuje)
        root = Path(os.environ.get("ProgramFiles", r"C:\Program Files"))
        path += [str(root / folder / "bin") for _, folder in PROGRAMS.values()]
        path.append(str(Path(os.environ.get("LOCALAPPDATA", "")) / "Programs" / "Ollama"))
    # katalog Pythona pierwszy w PATH, bo filtr jest wolany sama nazwa programu
    os.environ["PATH"] = os.pathsep.join([str(Path(sys.executable).parent), *path])

    check_json_files()
    SETTINGS.update(load_json(SETTINGS_FILE))
    os.environ["OLLAMA_HOST"] = SETTINGS["ollama_url"]   # ten sam adres dla polecen ollama serve / pull / rm


def build(ask_settings=False):
    """Tworzy dokumentacje; o ustawienia pyta tylko za pierwszym razem."""
    if (ask_settings or not SETTINGS["configured"]) and not setup():
        return
    if not shutil.which("doxygen"):
        install("doxygen")
    if not shutil.which("dot"):
        try:
            install("dot")
        except ERRORS as error:
            print(f"Blad: {error}\nDokumentacja powstanie bez grafow.")

    pages, ready, server = [], False, None
    if SETTINGS["translate"]:
        try:
            ready, server = prepare_ollama()
        except ERRORS as error:
            print(f"Blad: {error}")
    languages = SETTINGS["languages"]
    if not ready:
        # bez modelu: pierwszy jezyk, a pozostale tylko wtedy, gdy maja wczesniejsze tlumaczenia
        languages = [x for x in languages if x == languages[0] or translations_file(x).exists()]
        print("Bez nowych tlumaczen - brakujace opisy zostaja w oryginale.")
    try:
        for language in languages:
            if ready:
                try:
                    update_translations(language)
                except ERRORS as error:
                    print(f"Blad: {error}")
            try:
                pages.append((language, generate(language, languages)))
            except ERRORS as error:
                print(f"\nBlad: {error}")
    finally:
        if server:
            server.terminate()

    if not pages:
        raise RuntimeError("dokumentacja nie powstala.")
    print("\n" + "=" * 70 + "\nGOTOWE. Dokumentacje otwiera dwuklik na pliku:")
    for language, index in pages:
        print(f"  {LANGUAGES[language][1]}: {index}")
    print("=" * 70)
    if "--no-open" not in sys.argv:
        open_pages(index for _, index in pages)


def open_pages(pages):
    for index in pages:
        webbrowser.open(index.as_uri())


def only_one(action):
    """Dwa uruchomienia naraz niszczylyby sobie pliki. Blokade zwalnia system, takze po awarii programu."""
    def locked(*arguments):
        name = f"make_documentation_{zlib.crc32(str(HERE).encode()):08x}.lock"
        with open(Path(tempfile.gettempdir()) / name, "a") as file:
            try:
                if WINDOWS:
                    file.seek(0)
                    msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
                else:
                    fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                raise RuntimeError("ten program juz pracuje w innym oknie - poczekaj, az skonczy.")
            return action(*arguments)
    return locked


def run(action, *arguments):
    """Wykonuje polecenie; blad i Ctrl+C nie zamykaja programu. Zwraca kod wyjscia."""
    try:
        action(*arguments)
        return 0
    except KeyboardInterrupt:
        print("\nPrzerwane.")
    except ERRORS as error:
        print(f"\nBLAD: {error}")
    return 1


def main_menu():
    """Menu glowne; zwraca kod wyjscia ostatniego polecenia."""
    code, timeout, selected = 0, AUTO_START if SETTINGS["configured"] else None, 0
    while True:
        pages = [x for x in (HERE / f"html_{code_}" / "index.html" for code_ in LANGUAGES) if x.exists()]
        options = [("Utworz / zaktualizuj dokumentacje", only_one(build), ())]
        if pages:
            options.append(("Otworz gotowa dokumentacje", open_pages, (pages,)))
        options += [("Ustawienia (jezyki, tlumaczenie, model)", setup, ()), ("Odinstaluj / usun pliki", only_one(uninstall), ()),
                    ("Koniec", None, ())]
        try:
            choice = menu("=== Dokumentacja Mustang Radio ===", [name for name, *_ in options],
                          selected if selected >= 0 else len(options) - 1, timeout=timeout)
        except KeyboardInterrupt:
            return code
        if choice is None or options[choice][1] is None:
            return code
        code = run(options[choice][1], *options[choice][2])
        # po utworzeniu dokumentacji Enter konczy program
        timeout, selected = None, -1 if choice == 0 and code == 0 else 0


if __name__ == "__main__":
    if sys.argv[1:2] == ["--filter"]:   # --filter <jezyk> <plik>
        filter_source(sys.argv[3], sys.argv[2])
    elif not open_terminal():
        for stream in (sys.stdout, sys.stderr):   # znak spoza strony kodowej konsoli nie moze zatrzymac programu
            if hasattr(stream, "reconfigure"):
                stream.reconfigure(errors="replace")
        code = run(prepare)
        direct = {"--setup", "--no-open", "--uninstall"} & set(sys.argv)
        if code == 0 and not direct and sys.stdin and sys.stdin.isatty():
            code = main_menu()
        else:
            if code == 0:
                code = run(only_one(uninstall)) if "--uninstall" in direct else run(only_one(build), "--setup" in direct)
            # okno nie moze zniknac przed przeczytaniem wyniku
            run(ask, "\nEnter = koniec ")
        sys.exit(code)
