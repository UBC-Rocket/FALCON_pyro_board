/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "stdio.h"
#include "string.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart1;

PCD_HandleTypeDef hpcd_USB_DRD_FS;

/* USER CODE BEGIN PV */

// Note: Drogue is EMatch1, Main is EMatch2
// Enum class for FSM state
typedef enum {
  IDLE,
  E_MATCH_1_LIT, // drogue (1st)
  E_MATCH_2_LIT, // main (2nd)
} status_t;

static volatile status_t current_status = IDLE;

// Status byte bit definitions
#define STATUS_DROGUE_FIRED     (1 << 0) // 00000001
#define STATUS_MAIN_FIRED       (1 << 1) // 00000010
#define STATUS_DROGUE_FAIL      (1 << 2) // 00000100
#define STATUS_MAIN_FAIL        (1 << 3) // 00001000
#define STATUS_DROGUE_CONT_OK   (1 << 4) // 00010000
#define STATUS_MAIN_CONT_OK     (1 << 5) // 00100000
#define STATUS_DROGUE_FIRE_ACK  (1 << 6) // 01000000
#define STATUS_MAIN_FIRE_ACK    (1 << 7) // 10000000

// Current status byte sent to FC
static volatile uint8_t status_byte = 0x00; // 00000000

// FC byte-receiving and byte-trasmitting buffer
static uint8_t spi_rx_byte = 0;
static uint8_t spi_tx_byte = 0;

// Timing variables for ignition(can edit upon testing... ask Yara how long we need pins high for)
static uint32_t fire_start_time_1 = 0;
static uint32_t fire_start_time_2 = 0;
static uint32_t led_timer = 0;

static const uint32_t FIRE_PULSE_MS = 1000;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USB_DRD_FS_PCD_Init(void);
/* USER CODE BEGIN PFP */
// function declarations
static void continuity_check(void);
static void ignite_ematch(GPIO_TypeDef *port, uint16_t pin, uint8_t fired_flag, uint8_t ack_flag, uint32_t *fire_start_time);
static void uart_log(const char *msg);
static void uart_log_status(const char *event);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

// Function to process spi command from FC; either sends status req, fires drogue (ematch1), or main (ematch2)
static void process_spi_command(uint8_t command)
{
    char msg[64];

    //snprintf(msg, sizeof(msg), "SPI CMD RX: 0x%02X\r\n", command);
    uart_log(msg);

    switch (command)
    {
    case 0x55:
        uart_log_status("STATUS REQUEST");
        break;

    case 0x01:
        uart_log("CMD: FIRE DROGUE\r\n");
        if (!(status_byte & STATUS_DROGUE_FIRED)) current_status = E_MATCH_1_LIT;
        else uart_log("DROGUE ALREADY FIRED\r\n");
        break;

    case 0x02:
        uart_log("CMD: FIRE MAIN\r\n");
        if (!(status_byte & STATUS_MAIN_FIRED)) current_status = E_MATCH_2_LIT;
        else uart_log("MAIN ALREADY FIRED\r\n");
        break;

    default:
        uart_log("UNKNOWN CMD\r\n");
        break;
    }
}

// Override HAL Callback; triggered every time FC clocks SPI
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
	if (hspi->Instance == SPI1) {
		process_spi_command(spi_rx_byte);

		spi_tx_byte = status_byte;
		uart_log_status("callback");

		// Re arm SPI for next command
		HAL_SPI_TransmitReceive_IT(&hspi1, &spi_tx_byte, &spi_rx_byte, 1);
	}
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
  MX_SPI1_Init();
  MX_USART1_UART_Init();
  MX_USB_DRD_FS_PCD_Init();
  /* USER CODE BEGIN 2 */

  // HAL function for SPI data reception; receives data (from hspi1) and stores in buffer (spi_rx_byte)
  spi_tx_byte = status_byte;
  uart_log_status("started");

  HAL_SPI_TransmitReceive_IT(&hspi1, &spi_tx_byte, &spi_rx_byte, 1);

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

	  // Always run these regardless of SPI status

	  if (HAL_GetTick() - led_timer >= 1000)
	  {
		  HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_9);
		  led_timer = HAL_GetTick();
	  }

	  switch(current_status)
	  {
	  case IDLE:
		break;

	  case E_MATCH_1_LIT:
		ignite_ematch(IGN1_GPIO_Port, IGN1_Pin, STATUS_DROGUE_FIRED, STATUS_DROGUE_FIRE_ACK, &fire_start_time_1);
		if (fire_start_time_1 == 0) {
			current_status = IDLE;
		}
		break;

	  case E_MATCH_2_LIT:
		ignite_ematch(IGN2_GPIO_Port, IGN2_Pin, STATUS_MAIN_FIRED, STATUS_MAIN_FIRE_ACK, &fire_start_time_2);
		if (fire_start_time_2 == 0) {
			current_status = IDLE;
		}
		break;

	  default:
		current_status = IDLE;
		break;
	  }

	  continuity_check();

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

  /** Configure the main internal regulator output voltage
  */
  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_HSI48;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV1;
  RCC_OscInitStruct.PLL.PLLN = 8;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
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
  hspi1.Init.Mode = SPI_MODE_SLAVE;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_HARD_INPUT;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 7;
  hspi1.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi1.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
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
  huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart1.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetTxFifoThreshold(&huart1, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetRxFifoThreshold(&huart1, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_DisableFifoMode(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief USB_DRD_FS Initialization Function
  * @param None
  * @retval None
  */
static void MX_USB_DRD_FS_PCD_Init(void)
{

  /* USER CODE BEGIN USB_DRD_FS_Init 0 */

  /* USER CODE END USB_DRD_FS_Init 0 */

  /* USER CODE BEGIN USB_DRD_FS_Init 1 */

  /* USER CODE END USB_DRD_FS_Init 1 */
  hpcd_USB_DRD_FS.Instance = USB_DRD_FS;
  hpcd_USB_DRD_FS.Init.dev_endpoints = 8;
  hpcd_USB_DRD_FS.Init.Host_channels = 8;
  hpcd_USB_DRD_FS.Init.speed = PCD_SPEED_FULL;
  hpcd_USB_DRD_FS.Init.phy_itface = PCD_PHY_EMBEDDED;
  hpcd_USB_DRD_FS.Init.Sof_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.low_power_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.lpm_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.battery_charging_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.vbus_sensing_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.bulk_doublebuffer_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.iso_singlebuffer_enable = DISABLE;
  if (HAL_PCD_Init(&hpcd_USB_DRD_FS) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USB_DRD_FS_Init 2 */

  /* USER CODE END USB_DRD_FS_Init 2 */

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
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, EXT_INT_Pin|STAT_LEDR_Pin|STAT_LEDG_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, IGN2_Pin|IGN1_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : EXT_INT_Pin STAT_LEDR_Pin STAT_LEDG_Pin */
  GPIO_InitStruct.Pin = EXT_INT_Pin|STAT_LEDR_Pin|STAT_LEDG_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : IGN_CHK2_Pin */
  GPIO_InitStruct.Pin = IGN_CHK2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(IGN_CHK2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : IGN2_Pin IGN1_Pin */
  GPIO_InitStruct.Pin = IGN2_Pin|IGN1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : IGN_CHK1_Pin */
  GPIO_InitStruct.Pin = IGN_CHK1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(IGN_CHK1_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
// helper function definitions

static void continuity_check(void)
{
    static uint8_t prev_status = 0;

    // Drogue continuity: bit 0 = continuous (pin low), bit 1 = discontinuous (pin high)
    if (HAL_GPIO_ReadPin(IGN_CHK1_GPIO_Port, IGN_CHK1_Pin) == GPIO_PIN_SET)
        status_byte |= STATUS_DROGUE_CONT_OK;
    else
        status_byte &= ~STATUS_DROGUE_CONT_OK;

    // Main continuity: bit 0 = continuous (pin low), bit 1 = discontinuous (pin high)
    if (HAL_GPIO_ReadPin(IGN_CHK2_GPIO_Port, IGN_CHK2_Pin) == GPIO_PIN_SET)
        status_byte |= STATUS_MAIN_CONT_OK;
    else
        status_byte &= ~STATUS_MAIN_CONT_OK;

    if (prev_status != status_byte)
    {
        uart_log_status("CONTINUITY UPDATE");
        prev_status = status_byte;
    }
}

static void ignite_ematch(GPIO_TypeDef *port,
                          uint16_t pin,
                          uint8_t fired_flag,
                          uint8_t ack_flag,
                          uint32_t *fire_start_time)
{
    if (*fire_start_time == 0)
    {
        *fire_start_time = HAL_GetTick();
        HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);

        status_byte |= fired_flag;
        status_byte |= ack_flag;

        if (fired_flag == STATUS_DROGUE_FIRED)
            uart_log_status("DROGUE IGNITION START");
        else
            uart_log_status("MAIN IGNITION START");
    }
    else if (HAL_GetTick() - *fire_start_time >= FIRE_PULSE_MS)
    {
        HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
        *fire_start_time = 0;

        if (fired_flag == STATUS_DROGUE_FIRED)
            uart_log_status("DROGUE IGNITION COMPLETE");
        else
            uart_log_status("MAIN IGNITION COMPLETE");
    }
}

static void uart_log(const char *msg)
{
    HAL_UART_Transmit(&huart1, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
}

static void uart_log_status(const char *event)
{
    char buffer[128];
    snprintf(buffer, sizeof(buffer),
             "[%lu ms] %s | STATUS=0x%02X\r\n",
             HAL_GetTick(),
             event,
             status_byte);

    uart_log(buffer);
}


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
