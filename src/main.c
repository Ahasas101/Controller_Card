#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/adc.h"
#include "driver/ledc.h"
#include "ssd1306.h"
#include "driver/i2c.h"



#define OUT1_PIN               GPIO_NUM_2   // digital output ---> High if Voltage of Temp. Out of safe Range
#define OUT2_PIN               GPIO_NUM_4   // digital output ---> For FAN.
#define PWM_PIN                GPIO_NUM_5   // PWM output
#define ADC1_PIN               ADC1_CHANNEL_0  // GPIO36 ---> Vac Input
#define ADC2_PIN               ADC1_CHANNEL_3  // GPIO39 ---> Vdc Input
#define ADC3_PIN               ADC1_CHANNEL_6  // GPIO34 ---> Idc Input
#define ADC4_PIN               ADC1_CHANNEL_7  // GPIO35 ---> Temperature

#define I2C_MASTER_SCL_IO       22   // GPIO for SCL
#define I2C_MASTER_SDA_IO       21   // GPIO for SDA
#define I2C_MASTER_NUM          I2C_NUM_0
#define I2C_MASTER_FREQ_HZ      400000

#define LOWER_THRESHOLD_VOLTAGE             180   // Replace 180 by actual lower threshold voltage.
#define UPPER_THRESHOLD_VOLTAGE             220   // Replace 220 by actual upper threshold voltage.
#define UPPER_THRESHOLD_TEMPERATURE         50   // Replace 100 by actual upper threshold temperature.
#define LOWER_THRESHOLD_TEMPERATURE         5     // Replace 005 by actual lower threshold current.

#define VAC_MAX_FS   500.0f   // 500  is assumed as the max AC voltage
#define VDC_MAX_FS   200.0f   // 200  is assuemd as the max DC voltage
#define IDC_MAX_FS    30.0f   // 30   is assumed as the max dc current
#define TEMP_MAX_FS  100.0f   // 100 is the assumed as the max temperature

float get_Vac(void) { return (adc1_get_raw(ADC1_PIN) * VAC_MAX_FS) / 4095.0f; }
float get_Vdc(void) { return (adc1_get_raw(ADC2_PIN) * VDC_MAX_FS) / 4095.0f; }
float get_Idc(void) { return (adc1_get_raw(ADC3_PIN) * IDC_MAX_FS) / 4095.0f; }
float get_Temp(void) { return (adc1_get_raw(ADC4_PIN) * TEMP_MAX_FS) / 4095.0f; }



void oled_init(void);
void oled_print(int x, int y, const char *text, int font_size);
void init_gpio_outputs(void);
void init_pwm(void);
void init_adc(void);


SSD1306_t oled_dev; 
volatile float CurrentVoltage;
volatile float CurrentTemperature;
volatile float CurrentDcVoltage;
volatile float CurrentDcCurrent;



BaseType_t status;
TaskHandle_t ThresholdHandle;
void ThresholdHandler(void *parameters);
TaskHandle_t OledPrintHandle;
void OledPrintHandler(void *parameters);



void oled_init(void) 
{
    i2c_master_init(&oled_dev, I2C_MASTER_SDA_IO, I2C_MASTER_SCL_IO, -1);  
    oled_dev._address = 0x3C;          
    oled_dev._i2c_num = I2C_MASTER_NUM;
    ssd1306_init(&oled_dev, 128, 64);  
    ssd1306_clear_screen(&oled_dev, false);
    ssd1306_show_buffer(&oled_dev);
}

void init_gpio_outputs(void) 
{
    gpio_reset_pin(OUT1_PIN);
    gpio_set_direction(OUT1_PIN, GPIO_MODE_OUTPUT);
    gpio_reset_pin(OUT2_PIN);
    gpio_set_direction(OUT2_PIN, GPIO_MODE_OUTPUT);
}

void init_pwm(void) 
{
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_HIGH_SPEED_MODE,
        .duty_resolution  = LEDC_TIMER_8_BIT,
        .timer_num        = LEDC_TIMER_0,
        .freq_hz          = 1000,  
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ledc_timer_config(&ledc_timer);

    ledc_channel_config_t ledc_channel = {
        .gpio_num   = PWM_PIN,
        .speed_mode = LEDC_HIGH_SPEED_MODE,
        .channel    = LEDC_CHANNEL_0,
        .intr_type  = LEDC_INTR_DISABLE,
        .timer_sel  = LEDC_TIMER_0,
        .duty       = 0,  // not generating any thing currently(as not specified in the sheet)
        .hpoint     = 0
    };
    ledc_channel_config(&ledc_channel);

  
}

void init_adc(void) 
{
    adc1_config_width(ADC_WIDTH_BIT_12);  
    adc1_config_channel_atten(ADC1_PIN, ADC_ATTEN_DB_12);
    adc1_config_channel_atten(ADC2_PIN, ADC_ATTEN_DB_12);
    adc1_config_channel_atten(ADC3_PIN, ADC_ATTEN_DB_12);
    adc1_config_channel_atten(ADC4_PIN, ADC_ATTEN_DB_12);
}

void app_main(void) {
    
    init_gpio_outputs();
    //init_pwm();  will enable later when the further details will be communicated in the google sheets
    init_adc();
    oled_init();

    status = xTaskCreate(ThresholdHandler, "ThresholdTask", 2048, NULL, 4, &ThresholdHandle);
    configASSERT(status == pdPASS);
    status = xTaskCreate(OledPrintHandler, "OledPrintTask", 2048, NULL, 4, &OledPrintHandle);
    configASSERT(status == pdPASS);
}

void ThresholdHandler(void *parameters)
{
    while(1)
    {
       CurrentVoltage = get_Vac();
       CurrentTemperature = get_Temp(); 
       CurrentDcVoltage = get_Vdc();
       CurrentDcCurrent = get_Idc();
        if(CurrentVoltage < LOWER_THRESHOLD_VOLTAGE || CurrentVoltage > UPPER_THRESHOLD_VOLTAGE || \
        CurrentTemperature < LOWER_THRESHOLD_TEMPERATURE || CurrentTemperature > UPPER_THRESHOLD_TEMPERATURE)
        {
            gpio_set_level(OUT1_PIN, 1);
        }
        else
        {
            gpio_set_level(OUT1_PIN, 0);
        }
        vTaskDelay(pdMS_TO_TICKS(100)); 
    }
}

void OledPrintHandler(void *parameters)
{
    char buffer[32];

    while (1)
    {
        ssd1306_clear_screen(&oled_dev, false);

        snprintf(buffer, sizeof(buffer), "VAC: %.1f V", CurrentVoltage);
        ssd1306_display_text(&oled_dev, 0, buffer, strlen(buffer), false);

        snprintf(buffer, sizeof(buffer), "VDC: %.1f V", CurrentDcVoltage);
        ssd1306_display_text(&oled_dev, 1, buffer, strlen(buffer), false);

        snprintf(buffer, sizeof(buffer), "IDC: %.2f A", CurrentDcCurrent);
        ssd1306_display_text(&oled_dev, 2, buffer, strlen(buffer), false);

        snprintf(buffer, sizeof(buffer), "TEMP: %.1f C", CurrentTemperature);
        ssd1306_display_text(&oled_dev, 3, buffer, strlen(buffer), false);

        if (CurrentVoltage < LOWER_THRESHOLD_VOLTAGE ||
            CurrentVoltage > UPPER_THRESHOLD_VOLTAGE ||
            CurrentTemperature < LOWER_THRESHOLD_TEMPERATURE ||
            CurrentTemperature > UPPER_THRESHOLD_TEMPERATURE)
        {
            ssd1306_display_text(&oled_dev, 7, "ALERT!", 6, true);
        }
        else
        {
            ssd1306_display_text(&oled_dev, 7, "NORMAL", 6, false);
        }

        vTaskDelay(pdMS_TO_TICKS(1000)); 
    }
}
