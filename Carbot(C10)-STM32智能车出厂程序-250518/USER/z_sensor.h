#ifndef __SENSOR_H__
#define __SENSOR_H__

#include "stm32f10x_conf.h"

#define Trig(x) gpioB_pin_set(0, x);
#define Echo() GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_2)

//超声波初始化 + 测距(避障用)
void setup_sensor(void);
void setup_csb(void);
int get_csb_value(void);
int get_adc_csb_middle(void);

#endif
