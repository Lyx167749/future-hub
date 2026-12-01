#include "z_usart.h"
#include "z_global.h"	//车控/里程计全局变量(prad_*, uart_receive_buf, uart1_*, cmd_return)
#include "z_car.h"		//命令解析 parse_cmd(车体/$ 模式切换)

void tb_usart_init(void) {
	tb_usart1_init(115200);
	uart1_open();

	tb_usart2_init(115200);
	uart2_open();

	tb_usart3_init(115200);
	uart3_open();

	tb_interrupt_open();
	return;
}

void tb_usart1_init(u32 rate) {
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
	USART_ClockInitTypeDef USART_ClockInitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;


    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);
    USART_DeInit(USART1);
    /* Configure USART Tx as alternate function push-pull */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* Configure USART Rx as input floating */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    USART_InitStructure.USART_BaudRate = rate;
    USART_InitStructure.USART_WordLength = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits = USART_StopBits_1;
    USART_InitStructure.USART_Parity = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;

	USART_ClockInitStructure.USART_Clock = USART_Clock_Disable;
    USART_ClockInitStructure.USART_CPOL = USART_CPOL_Low;
    USART_ClockInitStructure.USART_CPHA = USART_CPHA_2Edge;
    USART_ClockInitStructure.USART_LastBit = USART_LastBit_Disable;
    USART_ClockInit(USART1, &USART_ClockInitStructure);
	USART_Init(USART1, &USART_InitStructure );

	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_0);
    NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
    //USART_ITConfig(USART1, USART_IT_TXE, ENABLE);

//	USART_ITConfig(USART1, USART_IT_PE, ENABLE);
//	USART_ITConfig(USART1, USART_IT_ERR, ENABLE);

	USART_Cmd(USART1, ENABLE);
}

void tb_usart2_init(u32 rate) {
	GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);
    USART_DeInit(USART2);
    /* Configure USART Tx as alternate function push-pull */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* Configure USART Rx as input floating */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    USART_InitStructure.USART_BaudRate = rate;
    USART_InitStructure.USART_WordLength = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits = USART_StopBits_1;
    USART_InitStructure.USART_Parity = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART2, &USART_InitStructure );

	NVIC_InitStructure.NVIC_IRQChannel = USART2_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 2;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

	USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);

//	USART_ITConfig(USART2, USART_IT_TXE, ENABLE);
//	USART_ITConfig(USART2, USART_IT_PE, ENABLE);
//	USART_ITConfig(USART2, USART_IT_ERR, ENABLE);

	USART_Cmd(USART2, ENABLE);
}

void tb_usart3_init(u32 rate) {
	GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;


	/* config USART3 clock */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

	/* USART3 GPIO config */
	/* Configure USART3 Tx (PB.10) as alternate function push-pull */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* Configure USART3 Rx (PB.11) as input floating */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* USART3 mode config */
	USART_InitStructure.USART_BaudRate = rate;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No ;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART3, &USART_InitStructure);

	NVIC_InitStructure.NVIC_IRQChannel = USART3_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 3;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

	USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);
    //USART_ITConfig(USART3, USART_IT_TXE, ENABLE);

	//USART_HalfDuplexCmd(USART3,ENABLE);

	USART_Cmd(USART3, ENABLE);
}

//从串口1发送一个字节
void tb_usart1_send_byte(u8 Data) {
	USART_SendData(USART1, Data);
	return;
}

void tb_usart1_send_nbyte(u8 *Data, u16 size) {
	u16 i = 0;
	for(i=0; i<size; i++) {
		USART_SendData(USART1, Data[i]);
		while(USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
	}
	return;
}
void tb_usart1_send_str(u8 *Data) {
	while(*Data) {
		USART_SendData(USART1, *Data++);
		while(USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
	}
	return;
}

//从串口2发送一个字节
void tb_usart2_send_byte(u8 Data) {
	USART_SendData(USART2, Data);
	return;
}

void tb_usart2_send_nbyte(u8 *Data, u16 size) {
	u16 i = 0;
	for(i=0; i<size; i++) {
		USART_SendData(USART2, Data[i]);
		while(USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET);
	}
	return;
}
void tb_usart2_send_str(u8 *Data) {
	while(*Data) {
		USART_SendData(USART2, *Data++);
		while(USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET);
	}
	return;
}

//从串口3发送一个字节
void tb_usart3_send_byte(u8 Data) {
	USART_SendData(USART3, Data);
	return;
}

void tb_usart3_send_nbyte(u8 *Data, u16 size) {
	u16 i = 0;
	for(i=0; i<size; i++) {
		USART_SendData(USART3, Data[i]);
		while(USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET);
	}
	return;
}
void tb_usart3_send_str(u8 *Data) {
	while(*Data) {
		USART_SendData(USART3, *Data++);
		while(USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET);
	}
	return;
}


/**========================中断处理函数=============================**/
//串口收发中断处理函数
int USART1_IRQHandler(void) {
	u8 sbuf_bak;
	static u16 buf_index = 0;

	if(USART_GetFlagStatus(USART1,USART_IT_RXNE)==SET) {
		USART_ClearITPendingBit(USART1, USART_IT_RXNE);
		sbuf_bak = USART_ReceiveData(USART1);
		if(uart1_get_ok)return 0;
		if(uart1_mode == 0) {
			if(sbuf_bak == '$') {			//命令模式 $XXX! (车体/$ 模式切换)
				uart1_mode = 1;
			}
			buf_index = 0;
		}

		uart_receive_buf[buf_index++] = sbuf_bak;

		if((uart1_mode == 1) && (sbuf_bak == '!')){
			uart_receive_buf[buf_index] = '\0';
			uart1_get_ok = 1;
		}

		if(buf_index >= UART_BUF_SIZE)buf_index = 0;

	}

	//发送中断 用前在初始化的时候请打开
	//if(USART_GetITStatus(USART1, USART_IT_TXE) != RESET) {
		//USART_SendData(USARTy, TxBuffer1[TxCounter1++]);
	//}
	return 0;
}

int USART2_IRQHandler(void) {
	u8 sbuf_bak;
	static u16 buf_index = 0;
	if(USART_GetFlagStatus(USART2,USART_IT_RXNE)==SET) {
		USART_ClearITPendingBit(USART2, USART_IT_RXNE);
		sbuf_bak = USART_ReceiveData(USART2);
		if(uart1_get_ok)return 0;
		if(uart1_mode == 0) {
			if(sbuf_bak == '$') {			//命令模式 $XXX!
				uart1_mode = 1;
			}
			buf_index = 0;
		}

		uart_receive_buf[buf_index++] = sbuf_bak;

		if((uart1_mode == 1) && (sbuf_bak == '!')){
			uart_receive_buf[buf_index] = '\0';
			uart1_get_ok = 1;
		}

		if(buf_index >= UART_BUF_SIZE)buf_index = 0;

	}

	//发送中断 用前在初始化的时候请打开
	//if(USART_GetITStatus(USART2, USART_IT_TXE) != RESET) {
		//USART_SendData(USARTy, TxBuffer1[TxCounter1++]);
	//}
	return 0;
}

int USART3_IRQHandler(void) {
	u8 sbuf_bak;
	static u16 buf_index = 0;
	if(USART_GetFlagStatus(USART3,USART_IT_RXNE)==SET) {
		USART_ClearITPendingBit(USART3, USART_IT_RXNE);
		sbuf_bak = USART_ReceiveData(USART3);
		if(uart1_get_ok)return 0;
		/* 原始回包缓冲:捕获总线字节,供PRAD里程轮询解析位置回包 */
		if(uart3_raw_len < UART3_RAW_SIZE) uart3_raw[uart3_raw_len++] = sbuf_bak;
		/* PRAD轮询模式(里程/嗅探读位置):回包只进uart3_raw,绝不进下方命令解析状态机。
		   否则"#006Pxxxx!"回包会被当成舵机指令:既置位uart1_get_ok令后续轮回包
		   在开头被丢弃(里程n<4恒为0),又被parse_action原样回发总线造成刷屏/乱指令 */
		if(prad_polling) return 0;
		/* PRAD回包捕获。期望读位置回包时,把"#xxxPxxxx!"抓进专用缓冲,
		   不进通用解析器,避免回包被误当成舵机运动指令 */
		if(prad_capture_en) {
			static u8 prad_idx = 0;
			static u8 prad_active = 0;
			if(sbuf_bak == '#') { prad_idx = 0; prad_active = 1; }
			if(prad_active) {
				prad_buf[prad_idx] = sbuf_bak;
				if(sbuf_bak == '!' || prad_idx >= (PRAD_BUF_SIZE - 2)) {
					prad_buf[prad_idx + 1] = '\0';
					prad_ok = 1;
					prad_active = 0;
					prad_capture_en = 0;
				}
				prad_idx++;
			}
			return 0;
		}
		if(uart1_mode == 0) {
			if(sbuf_bak == '$') {			//命令模式 $XXX! (车体/$ 模式切换,来自蓝牙等)
				uart1_mode = 1;
			}
			buf_index = 0;
		}

		uart_receive_buf[buf_index++] = sbuf_bak;

		if((uart1_mode == 1) && (sbuf_bak == '!')){
			uart_receive_buf[buf_index] = '\0';
			uart1_get_ok = 1;
		}

		if(buf_index >= UART_BUF_SIZE)buf_index = 0;

	}

	//发送中断 用前在初始化的时候请打开
	//if(USART_GetITStatus(USART3, USART_IT_TXE) != RESET) {
		//USART_SendData(USARTy, TxBuffer1[TxCounter1++]);
	//}
	return 0;
}



void uart1_send_str(u8 *str) {
	tb_usart1_send_str(str);
}

void uart1_send_nbyte(u8 *Data, u16 size) {
	tb_usart1_send_nbyte(Data, size);
}

void uart1_send_byte(u8 data) {
	tb_usart1_send_byte(data);
}



void uart2_send_str(u8 *str) {
	tb_usart2_send_str(str);
}


void uart2_send_nbyte(u8 *Data, u16 size) {
	tb_usart2_send_nbyte(Data, size);
}

void uart2_send_byte(u8 data) {
	tb_usart2_send_byte(data);
}


void zx_uart_send_str(u8 *str) {
	uart1_get_ok  = 1;
	tb_usart3_send_str(str);
	tb_usart1_send_str(str);
	uart1_get_ok = 0;
}


void uart3_send_str(u8 *str) {
	tb_usart3_send_str(str);
}


void uart3_send_nbyte(u8 *Data, u16 size) {
	tb_usart3_send_nbyte(Data, size);
}

void uart3_send_byte(u8 data) {
	tb_usart3_send_byte(data);
}


/* ============ 初始化/主循环封装(由 main() 调用) ============ */

//初始化串口1 用于下载动作组/PC通信(XCOM),115200
void setup_uart1(void) {
	tb_usart1_init(115200);
	uart1_open();
}

//初始化串口2(预留,本工程未启用)
void setup_uart2(void) {
	tb_usart2_init(115200);
	uart2_open();
}

//初始化串口3 用于底板总线、蓝牙、lora,115200
void setup_uart3(void) {
	tb_usart3_init(115200);
	uart3_open();
	//总线输出 复位总线舵机 串口3即为总线串口
	zx_uart_send_str((u8 *)"#255P1500T2000!");
}

//初始化总中断
void setup_interrupt(void) {
	tb_interrupt_open();
}

//串口数据接收处理:仅处理 $XXX! 车体/$ 模式命令(parse_cmd),其余模式已随舵机/动作组删除
void loop_uart(void) {
	if(uart1_get_ok) {
		if(uart1_mode == 1) {
			parse_cmd(uart_receive_buf);
		}
		uart1_mode = 0;
		uart1_get_ok = 0;
		uart1_open();
	}
	return;
}
