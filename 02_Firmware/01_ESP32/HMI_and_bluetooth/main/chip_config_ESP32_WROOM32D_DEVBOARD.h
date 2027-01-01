#pragma once

//task to core assigment
#define TASK_TO_CORE1		1
#define I2C_SLAVE_CORE		TASK_TO_CORE1	//rdzeń CAŁEGO I2C slave: przerwanie sterownika + taski "I2C slave rx" / "I2C slave tx" - muszą być na tym samym rdzeniu (opis: i2cSlaveDriverInstallTask, i2c_engine_slave.cpp); na rdzeniu 0 pracuje BT

//Please set your hardware details - BEGINNING
#define I2C_MASTER_PORT					1
#define I2C_MASTER_PIN_SDA				GPIO_NUM_19
#define I2C_MASTER_PIN_SCL				GPIO_NUM_18
#define	I2C_MASTER_SPEED				400000								//DO NOT CHANGE
#define	I2C_MASTER_RX_BEFFER			10
#define	I2C_MASTER_TX_BEFFER			10
#define MCP23008_I2C_DEVICE_OPCODE		0b0100000

#define I2C_SLAVE_PORT					0
#define I2C_SLAVE_PIN_SDA				GPIO_NUM_21
#define I2C_SLAVE_PIN_SCL				GPIO_NUM_22
#define	I2C_SLAVE_SPEED					100000								//DO NOT CHANGE
#define I2C_SLAVE_INTERRUP_REQUEST_PIN	GPIO_NUM_0

//i2s pins assigment
#define I2S_PIN_BCK		GPIO_NUM_26
#define I2S_PIN_WS		GPIO_NUM_27
#define I2S_PIN_OUT		GPIO_NUM_25

//input buttons and rotary encoder configuration
#define BUT_0	GPIO_NUM_33						//DO NOT CHANGE
#define BUT_1	GPIO_NUM_36						//DO NOT CHANGE
#define BUT_2	GPIO_NUM_39						//DO NOT CHANGE
#define BUT_3	GPIO_NUM_34						//DO NOT CHANGE
#define BUT_4	GPIO_NUM_35						//DO NOT CHANGE
#define BUT_5	GPIO_NUM_32						//DO NOT CHANGE
#define BUT_6	GPIO_NUM_23						//DO NOT CHANGE
#define VolBut	BUT_0							//DO NOT CHANGE
#define EquBut	BUT_6							//DO NOT CHANGE
#define VolRot_A	GPIO_NUM_2					//DO NOT CHANGE
#define VolRot_B	GPIO_NUM_4					//DO NOT CHANGE
#define EquRot_A	GPIO_NUM_17					//DO NOT CHANGE
#define EquRot_B	GPIO_NUM_5					//DO NOT CHANGE
#define LED_DISPLAY_GPIO	GPIO_NUM_16
//pozycje diod sygnalizacyjnych na taśmie WS2812, liczone od 1 (1 = pierwsza za GPIO), pozostałe to podświetlenie; płytka LED final: 1, 2, 3
#define LED_AUDIO_SOURCE_POSITION_IN_WIRE		(LED_DISPLAY_LEDS_QUANTITY - 2)
#define LED_PERIPHERY_SOURCE_POSITION_IN_WIRE	(LED_DISPLAY_LEDS_QUANTITY - 1)
#define LED_ERROR_POSITION_IN_WIRE				LED_DISPLAY_LEDS_QUANTITY

//rodzaj diod RGB na taśmie (kolejność GRB): odkomentować DOKŁADNIE JEDEN; zmienia tylko czasy impulsów
#define LED_TYPE_WS2812B			//starsza WS2812B: jedynka 0,9 / 0,3 us
//#define LED_TYPE_WS2812B_V5		//WS2812B-V5, WS2813B-V5: jedynka 0,6 / 0,6 us
//#define LED_TYPE_SK6812			//SK6812 RGB (nie RGBW): jedynka 0,6 / 0,6 us

#if (defined(LED_TYPE_WS2812B) + defined(LED_TYPE_WS2812B_V5) + defined(LED_TYPE_SK6812)) != 1
#error "Wybierz dokladnie jeden rodzaj diod LED_TYPE_..."
#endif

#ifdef LED_TYPE_WS2812B
#define LED_DISPLAY_MODEL	LED_MODEL_WS2812
#else
#define LED_DISPLAY_MODEL	LED_MODEL_SK6812	//te same czasy pasują do WS2812B-V5
#endif

//stepper motor and optotransistor sensors connected to MCP23008
#define SENSOR_EQU_SIDE_MASK		(1<<7)
#define SENSOR_VOL_SIDE_MASK		(1<<6)
#define MOTOR_FAULT_MASK			(1<<5)
#define MOTOR_DIRECTION_MAKS		(1<<4)
#define MOTOR_STEP_MASK				(1<<3)
#define MOTOR_NOT_SLEEP_MASK		(1<<2)
#define POWER_SUPPLU_SUSTAIN_MASK	(1<<1)
#define POWER_OFF_GPIO_RELEASE_MS	2000	//[ms] power off: po tym czasie GP1 wraca na 0 (ESP32 zasilany z USB) - inaczej Power ON nie włączy przekaźnika; ta sama wartość w STM32 (hwConfigFile.h)
//#define INTERRUP_REQUEST_MASK	(1<<0)
