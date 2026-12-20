/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Incident Recorder - Lab 1: bring-up of the STM32F103C8
  *                   (Blue Pill) platform in the Wokwi simulator.
  *
  *  What this firmware does (see docs/report.md):
  *    1. prints a greeting over USART1 (PA9/PA10, 115200 8N1);
  *    2. scans the I2C1 bus (PB6/PB7) and reads WHO_AM_I of MPU-6050 and
  *       CHIP_ID of BMP180;
  *    3. probes a microSD card over SPI1 (PA5/PA6/PA7, CS = PA4):
  *       CMD0 + CMD8 in SPI mode;
  *    4. samples the photoresistor on ADC1_IN0 (PA0);
  *    5. every second prints "tick N", blinks the on-board LED (PC13) and
  *       reports the button on PB12 (arm / disarm), lighting LED PB13.
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <stdint.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define I2C_ADDR_MPU6050   0x68U   /* AD0 = GND                              */
#define I2C_ADDR_BMP180    0x77U
#define MPU6050_REG_WHOAMI 0x75U   /* expected value 0x68                    */
#define MPU6050_REG_PWR1   0x6BU   /* PWR_MGMT_1: write 0 to leave sleep     */
#define MPU6050_REG_ACCEL  0x3BU   /* ACCEL_XOUT_H ... ACCEL_ZOUT_L          */
#define BMP180_REG_CHIPID  0xD0U   /* expected value 0x55                    */
#define VDDA_MV            3300U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

I2C_HandleTypeDef hi2c1;

SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* printf() -> USART1. Called by newlib; the timeout keeps the firmware alive
 * even if nobody listens on the line. */
int _write(int fd, char *p, int n)
{
  (void)fd;
  HAL_UART_Transmit(&huart1, (uint8_t *)p, (uint16_t)n, 1000U);
  return n;
}

static void report(const char *dev, const char *what, int ok)
{
  /* machine-readable line (FR-12) + human-readable text */
  printf("SELFTEST,%s,%s  (%s)\r\n", dev, ok ? "OK" : "FAIL", what);
}

/* ---- I2C ---------------------------------------------------------------- */
static void I2C_Scan(void)
{
  uint8_t found = 0;

  printf("[I2C1] scan 0x01..0x7F (PB6=SCL, PB7=SDA, 100 kHz)\r\n");
  for (uint8_t addr = 1U; addr < 128U; addr++)
  {
    if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1U, 5U) == HAL_OK)
    {
      printf("  -> ACK from 0x%02X\r\n", addr);
      found++;
    }
  }
  if (found == 0U)
  {
    printf("  -> no ACK at all (check wiring / pull-ups)\r\n");
  }
  printf("[I2C1] devices found: %u\r\n", (unsigned)found);
}

/* Register read with diagnostics and a fallback for simulators that do not
 * support a repeated START: first HAL_I2C_Mem_Read, then write-register +
 * separate read. After a failure the peripheral is re-initialised, otherwise the
 * bus can stay busy and break every following transfer. */
static void I2C_Recover(void)
{
  (void)HAL_I2C_DeInit(&hi2c1);
  (void)HAL_I2C_Init(&hi2c1);
}

static HAL_StatusTypeDef I2C_ReadReg(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t n)
{
  HAL_StatusTypeDef st = HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(addr7 << 1), reg,
                                          I2C_MEMADD_SIZE_8BIT, buf, n, 100U);
  if (st == HAL_OK)
  {
    return st;
  }
  printf("[I2C1] 0x%02X reg 0x%02X: Mem_Read failed (status=%d, error=0x%lX)\r\n",
         addr7, reg, (int)st, (unsigned long)HAL_I2C_GetError(&hi2c1));
  I2C_Recover();

  st = HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(addr7 << 1), &reg, 1U, 100U);
  if (st == HAL_OK)
  {
    st = HAL_I2C_Master_Receive(&hi2c1, (uint16_t)(addr7 << 1), buf, n, 100U);
  }
  printf("[I2C1] 0x%02X reg 0x%02X: write+read fallback %s (status=%d, error=0x%lX)\r\n",
         addr7, reg, st == HAL_OK ? "OK" : "failed", (int)st,
         (unsigned long)HAL_I2C_GetError(&hi2c1));
  if (st != HAL_OK)
  {
    I2C_Recover();
  }
  return st;
}

static void I2C_Probe_MPU6050(void)
{
  uint8_t id = 0U;
  uint8_t zero = 0U;
  uint8_t raw[6];

  if (I2C_ReadReg(I2C_ADDR_MPU6050, MPU6050_REG_WHOAMI, &id, 1U) != HAL_OK)
  {
    report("MPU6050", "no answer on I2C 0x68", 0);
    return;
  }
  printf("[MPU6050] WHO_AM_I = 0x%02X (expected 0x68)\r\n", id);
  report("MPU6050", "WHO_AM_I", id == 0x68U);

  /* leave sleep mode and read one accelerometer sample (+-2 g, 16384 LSB/g) */
  if (HAL_I2C_Mem_Write(&hi2c1, I2C_ADDR_MPU6050 << 1, MPU6050_REG_PWR1,
                        I2C_MEMADD_SIZE_8BIT, &zero, 1U, 100U) == HAL_OK &&
      I2C_ReadReg(I2C_ADDR_MPU6050, MPU6050_REG_ACCEL, raw, 6U) == HAL_OK)
  {
    int16_t ax = (int16_t)((raw[0] << 8) | raw[1]);
    int16_t ay = (int16_t)((raw[2] << 8) | raw[3]);
    int16_t az = (int16_t)((raw[4] << 8) | raw[5]);
    printf("[MPU6050] accel raw: x=%d y=%d z=%d  (~%ld mg on Z)\r\n",
           ax, ay, az, ((long)az * 1000L) / 16384L);
  }
  else
  {
    printf("[MPU6050] accel read failed\r\n");
  }
}

static void I2C_Probe_BMP180(void)
{
  uint8_t id = 0U;

  if (I2C_ReadReg(I2C_ADDR_BMP180, BMP180_REG_CHIPID, &id, 1U) != HAL_OK)
  {
    report("BMP180", "no answer on I2C 0x77", 0);
    return;
  }
  printf("[BMP180] CHIP_ID = 0x%02X (expected 0x55)\r\n", id);
  report("BMP180", "CHIP_ID", id == 0x55U);
}

/* ---- SPI + microSD in SPI mode ------------------------------------------ */
static uint8_t sd_bitbang;     /* 1 = software SPI on the same pins (fallback) */

/* Software SPI mode 0, MSB first. Used when the simulator's SPI peripheral model
 * does not return data from the card; the pins and the card protocol are the same. */
static void SD_BitBangInit(void)
{
  GPIO_InitTypeDef g = {0};
  (void)HAL_SPI_DeInit(&hspi1);
  g.Pin = GPIO_PIN_5 | GPIO_PIN_7;               /* SCK, MOSI */
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_6;                            /* MISO */
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &g);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, GPIO_PIN_SET);
  sd_bitbang = 1U;
}

static uint8_t SD_Xfer(uint8_t out)
{
  uint8_t in = 0xFFU;
  if (sd_bitbang != 0U)
  {
    in = 0U;
    for (uint8_t bit = 0U; bit < 8U; bit++)
    {
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, (out & 0x80U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
      out = (uint8_t)(out << 1);
      for (volatile uint32_t d = 0U; d < 200U; d++) { }   /* ~100 kHz */
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
      in = (uint8_t)((in << 1) | (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_SET ? 1U : 0U));
      for (volatile uint32_t d = 0U; d < 200U; d++) { }
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
    }
    return in;
  }
  (void)HAL_SPI_TransmitReceive(&hspi1, &out, &in, 1U, 10U);
  return in;
}

static uint8_t sd_dbg[10];     /* raw bytes read while waiting for R1 (diagnostics) */

static uint8_t SD_Cmd(uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t *r7)
{
  uint8_t r1 = 0xFFU;

  for (uint8_t i = 0U; i < sizeof(sd_dbg); i++)
  {
    sd_dbg[i] = 0xEEU;       /* marker: byte not read */
  }
  (void)SD_Xfer(0xFFU);
  (void)SD_Xfer((uint8_t)(0x40U | cmd));
  (void)SD_Xfer((uint8_t)(arg >> 24));
  (void)SD_Xfer((uint8_t)(arg >> 16));
  (void)SD_Xfer((uint8_t)(arg >> 8));
  (void)SD_Xfer((uint8_t)arg);
  (void)SD_Xfer(crc);

  for (uint8_t i = 0U; i < 10U && r1 == 0xFFU; i++)
  {
    r1 = SD_Xfer(0xFFU);
    sd_dbg[i] = r1;
  }
  if (r7 != NULL && r1 != 0xFFU)
  {
    for (uint8_t i = 0U; i < 4U; i++)
    {
      r7[i] = SD_Xfer(0xFFU);
    }
  }
  return r1;
}

static uint8_t SD_Reset(void)
{
  uint8_t r1;
  /* >= 74 clock pulses with CS high and MOSI high */
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
  for (uint8_t i = 0U; i < 10U; i++)
  {
    (void)SD_Xfer(0xFFU);
  }

  {
    uint8_t idle[4];
    for (uint8_t i = 0U; i < 4U; i++)
    {
      idle[i] = SD_Xfer(0xFFU);
    }
    printf("[SPI1] MISO with CS high: %02X %02X %02X %02X\r\n", idle[0], idle[1], idle[2], idle[3]);
  }

  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET);
  r1 = SD_Cmd(0U, 0U, 0x95U, NULL);                 /* CMD0: GO_IDLE_STATE */
  printf("[SPI1] CMD0 raw bytes while waiting for R1: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X\r\n",
         sd_dbg[0], sd_dbg[1], sd_dbg[2], sd_dbg[3], sd_dbg[4],
         sd_dbg[5], sd_dbg[6], sd_dbg[7], sd_dbg[8], sd_dbg[9]);
  printf("[SPI1] CMD0 -> R1 = 0x%02X (expected 0x01 = idle)\r\n", r1);

  return r1;
}

static void SPI_Probe_SD(void)
{
  uint8_t r7[4] = {0};
  uint8_t r1;

  printf("[SPI1] microSD probe (PA5=SCK, PA6=MISO, PA7=MOSI, PA4=CS)\r\n");

  r1 = SD_Reset();
  if (r1 != 0x01U)
  {
    printf("[SPI1] SPI peripheral gave no card answer -> trying software SPI on the same pins\r\n");
    SD_BitBangInit();
    r1 = SD_Reset();
    printf("[SPI1] software SPI: CMD0 -> R1 = 0x%02X\r\n", r1);
  }
  report("SD_CMD0", "SPI-mode reset", r1 == 0x01U);

  r1 = SD_Cmd(8U, 0x000001AAU, 0x87U, r7);          /* CMD8: SEND_IF_COND  */
  printf("[SPI1] CMD8 -> R1 = 0x%02X, R7 = %02X %02X %02X %02X "
         "(expected 01 | 00 00 01 AA)\r\n", r1, r7[0], r7[1], r7[2], r7[3]);
  report("SD_CMD8", "voltage check", r1 == 0x01U && r7[2] == 0x01U && r7[3] == 0xAAU);

  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
  (void)SD_Xfer(0xFFU);
}

/* ---- ADC ----------------------------------------------------------------- */
static int ADC_ReadLight(uint32_t *raw, uint32_t *mv)
{
  if (HAL_ADC_Start(&hadc1) != HAL_OK)
  {
    return 0;
  }
  if (HAL_ADC_PollForConversion(&hadc1, 10U) != HAL_OK)
  {
    (void)HAL_ADC_Stop(&hadc1);
    return 0;
  }
  *raw = HAL_ADC_GetValue(&hadc1);
  (void)HAL_ADC_Stop(&hadc1);
  *mv = (*raw * VDDA_MV) / 4095U;
  return 1;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  setvbuf(stdout, NULL, _IONBF, 0);

  printf("\r\n========================================\r\n");
  printf("hello from STM32 Blue Pill (F103C8)\r\n");
  printf("Incident Recorder, lab 1: platform bring-up\r\n");
  printf("SYSCLK = %lu Hz, HCLK = %lu Hz, PCLK1 = %lu Hz, PCLK2 = %lu Hz\r\n",
         HAL_RCC_GetSysClockFreq(), HAL_RCC_GetHCLKFreq(),
         HAL_RCC_GetPCLK1Freq(), HAL_RCC_GetPCLK2Freq());
  report("UART1", "USART1 115200 8N1", 1);

  I2C_Scan();
  I2C_Probe_MPU6050();
  I2C_Probe_BMP180();
  SPI_Probe_SD();

  {
    uint32_t raw = 0U, mv = 0U;
    int ok = ADC_ReadLight(&raw, &mv);
    printf("[ADC1] IN0 (PA0) = %lu (%lu mV)\r\n", raw, mv);
    report("ADC_LIGHT", "ADC1 single conversion", ok);
  }
  printf("========================================\r\n");
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  uint32_t next_tick_ms = HAL_GetTick() + 1000U;
  uint32_t seconds = 0U;
  GPIO_PinState btn_prev = GPIO_PIN_SET;     /* pull-up: released = 1 */
  uint8_t armed = 0U;

  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* button: poll every 10 ms, falling edge = pressed */
    GPIO_PinState btn = HAL_GPIO_ReadPin(BTN_ARM_GPIO_Port, BTN_ARM_Pin);
    if (btn_prev == GPIO_PIN_SET && btn == GPIO_PIN_RESET)
    {
      armed ^= 1U;
      HAL_GPIO_WritePin(LED_EVENT_GPIO_Port, LED_EVENT_Pin,
                        armed ? GPIO_PIN_SET : GPIO_PIN_RESET);
      printf("[BTN] PB12 pressed -> %s (t = %lu ms)\r\n",
             armed ? "ARMED" : "DISARMED", HAL_GetTick());
      HAL_Delay(30U);                        /* simple debounce */
      btn = HAL_GPIO_ReadPin(BTN_ARM_GPIO_Port, BTN_ARM_Pin);
    }
    btn_prev = btn;

    if ((int32_t)(HAL_GetTick() - next_tick_ms) >= 0)
    {
      uint32_t raw = 0U, mv = 0U;
      next_tick_ms += 1000U;
      seconds++;
      HAL_GPIO_TogglePin(LED_BOARD_GPIO_Port, LED_BOARD_Pin);
      if (ADC_ReadLight(&raw, &mv))
      {
        printf("tick %lu  | light ADC = %lu (%lu mV) | %s\r\n",
               seconds, raw, mv, armed ? "armed" : "disarmed");
      }
      else
      {
        printf("tick %lu  | ADC error\r\n", seconds);
      }
    }
    HAL_Delay(10U);
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */
  /* self-calibration is recommended after power-up; a failure is not fatal */
  (void)HAL_ADCEx_Calibration_Start(&hadc1);
  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LED_BOARD_GPIO_Port, LED_BOARD_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LED_EVENT_GPIO_Port, LED_EVENT_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : LED_BOARD_Pin */
  GPIO_InitStruct.Pin = LED_BOARD_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_BOARD_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : SD_CS_Pin */
  GPIO_InitStruct.Pin = SD_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(SD_CS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : BTN_ARM_Pin */
  GPIO_InitStruct.Pin = BTN_ARM_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BTN_ARM_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LED_EVENT_Pin */
  GPIO_InitStruct.Pin = LED_EVENT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_EVENT_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
    /* fast blink of the on-board LED (PC13) = an init step failed */
    GPIOC->BSRR = (uint32_t)LED_BOARD_Pin << 16U;
    for (volatile uint32_t i = 0; i < 200000U; i++) {}
    GPIOC->BSRR = LED_BOARD_Pin;
    for (volatile uint32_t i = 0; i < 200000U; i++) {}
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
