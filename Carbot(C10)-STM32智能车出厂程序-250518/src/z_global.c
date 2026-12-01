#include "z_global.h"
#include "stm32f10x_conf.h"


u8 cmd_return[CMD_RETURN_SIZE];
u8 uart_receive_buf[UART_BUF_SIZE], uart1_get_ok, uart1_mode;

/* ============ 车体宏控制 + 里程计(闭环) ============ */
volatile u8  car_mode = CAR_MODE_STOP;
volatile int car_target = 0;
volatile int car_cur = 0;
volatile u8  prad_capture_en = 0;
volatile u8  prad_ok = 0;
volatile u8  prad_buf[PRAD_BUF_SIZE];
u8  uart3_raw[UART3_RAW_SIZE] = {0};
u16 uart3_raw_len = 0;
volatile u8 prad_polling = 0;


void setup_global(void) {
	tb_global_init();
}

void tb_global_init(void) {
	//(原舵机初始化已随舵机模块删除;此处保留占位,便于将来扩展全局初始化)
	return;
}


uint16_t str_contain_str(unsigned char *str, unsigned char *str2) {
	unsigned char *str_temp, *str_temp2;
	str_temp = str;
	str_temp2 = str2;
	while(*str_temp) {
		if(*str_temp == *str_temp2) {
			while(*str_temp2) {
				if(*str_temp++ != *str_temp2++) {
					str_temp = str_temp - (str_temp2-str2) + 1;
					str_temp2 = str2;
					break;
				}
			}
			if(!*str_temp2) {
				return (str_temp-str);
			}

		} else {
			str_temp++;
		}
	}
	return 0;
}

void selection_sort(int *a, int len) {
    int i,j,mi,t;
    for(i=0;i<len-1;i++) {
        mi = i;
        for(j=i+1;j<len;j++) {
            if(a[mi] > a[j]) {
                mi = j;
            }
        }

        if(mi != i) {
            t = a[mi];
            a[mi] = a[i];
            a[i] = t;
        }
    }
}

//int型 取绝对值函数
int abs_int(int int1) {
	if(int1 > 0)return int1;
	return (-int1);
}
