
#include "main.h"
#include "debug.h"
#include <stdio.h> 

void CSN_Reset(){HAL_GPIO_WritePin(SPI1_CSN_GPIO_Port,SPI1_CSN_Pin,GPIO_PIN_RESET);}
void CSN_Set(){HAL_GPIO_WritePin(SPI1_CSN_GPIO_Port,SPI1_CSN_Pin,GPIO_PIN_SET);}


void SPI_TransmitReceive(uint8_t send_buff[],uint8_t receive_buff[], int length)
{ 
    CSN_Reset();
    HAL_Delay(1);
    HAL_SPI_TransmitReceive(&hspi1,send_buff,receive_buff, length,100);
    HAL_Delay(1);
    CSN_Set();
}

void REG_Write(uint8_t reg, uint8_t val, uint8_t* status){
    uint8_t reg_masked = (reg&0x1F);
    uint8_t write_command = (0x20 | reg_masked);
    uint8_t send_buff[] = {write_command,val};
    uint8_t receive_buff[2];
    SPI_TransmitReceive(send_buff,receive_buff,sizeof(send_buff));
    *status = receive_buff[0];
}
void REG_Read(uint8_t reg, uint8_t* reg_val){
    uint8_t read_command = (reg&0x1F);
    uint8_t dummy = 0xFF;
    uint8_t send_buff[] = {read_command,dummy};
    uint8_t receive_buff[2];
    SPI_TransmitReceive(send_buff,receive_buff,2);
    *reg_val = receive_buff[1];
}


void UART_Transmit(char send_buff[],int length){
    HAL_UART_Transmit(&huart1,(uint8_t *)send_buff,length,100);
}

