/*
 * Master_LCD_SRF05_UART.c
 * Maestro I2C + LCD + UART0 (D0/D1)
 * - I2C: pide medición al Esclavo 0x20 (SRF05 TRIG=D7, ECHO=D2)
 *        y luego lee 1 byte con la distancia (cm).
 * - LCD: Fila 0: "HOLA"
 *        Fila 1: "Dist: ### cm" o "Dist: ERR"
 * - UART0: envía la distancia como línea ASCII "###\n" hacia el ESP32
 */

#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>
#include <stdio.h>
#include "LCD8bits.h"
#include "I2C.h"
#include "UART.h"   // <-- librería UART (UART_init, UART_sendString, ...)

#define SLAVE1_ADDR   0x20
#define CMD_MEASURE   0x01
#define UART_BAUD     9600

// -------- Prototipos --------
static uint8_t pedir_medicion(void);
static uint8_t leer_distancia(uint8_t* out_cm);
static void    mostrar_distancia(uint8_t ok, uint8_t cm);
static void    enviar_uart_dist(uint8_t ok, uint8_t cm);

// -------- Implementación --------
static uint8_t pedir_medicion(void)
{
    uint8_t st = I2C_Start((SLAVE1_ADDR << 1) | TW_WRITE);
    if (st != TW_MT_SLA_ACK) { I2C_Stop(); return 0; }

    st = I2C_Write(CMD_MEASURE);
    if (st != TW_MT_DATA_ACK) { I2C_Stop(); return 0; }

    I2C_Stop();
    return 1;
}

static uint8_t leer_distancia(uint8_t* out_cm)
{
    uint8_t st = I2C_Start((SLAVE1_ADDR << 1) | TW_READ);
    if (st != TW_MR_SLA_ACK) { I2C_Stop(); return 0; }

    uint8_t data = I2C_ReadNACK();
    I2C_Stop();

    *out_cm = data;
    return 1;
}

static void mostrar_distancia(uint8_t ok, uint8_t cm)
{
    char linea[17];

    // Fila 0, saludo fijo
    LCD_sendStringXY(0, 0, "HOLA            ");

    if (!ok || cm == 0xFF) {
        LCD_sendStringXY(1, 0, "Dist: ERR       ");
        return;
    }

    snprintf(linea, sizeof(linea), "Dist: %3u cm", cm);
    LCD_sendStringXY(1, 0, "                ");
    LCD_sendStringXY(1, 0, linea);
}

static void enviar_uart_dist(uint8_t ok, uint8_t cm)
{
    if (!ok || cm == 0xFF) {
        UART_sendString("-1\n");   // marca de error
        return;
    }
    char buf[8];
    snprintf(buf, sizeof(buf), "%u", cm);
    UART_sendString(buf);
    UART_sendChar('\n');           // LF ? ideal para Serial Plotter
}

int main(void)
{
    // Inits
    LCD_init();
    LCD_clear();
    I2C_MasterInit();
    UART_init(UART_BAUD);   // UART0 en D0/D1 (RX0/TX1) hacia ESP32

    LCD_sendStringXY(0, 0, "HOLA");
    LCD_sendStringXY(1, 0, "Iniciando...    ");
    _delay_ms(600);

    while (1) {
        // Turno 1: pedir medición
        if (!pedir_medicion()) {
            LCD_sendStringXY(1, 0, "I2C W ERR       ");
            enviar_uart_dist(0, 0xFF);     // reporta error por UART
            _delay_ms(300);
            continue;
        }

        // Dar tiempo al esclavo para medir (SRF05 ~30 ms máx). Margen seguro:
        _delay_ms(40);

        // Turno 2: leer resultado, con reintentos si aún está ocupado (0xFF)
        uint8_t cm    = 0xFF;
        uint8_t ok    = 0;
        uint8_t tries = 3;

        while (tries--) {
            ok = leer_distancia(&cm);
            if (ok && cm != 0xFF) break;   // dato válido
            _delay_ms(15);                  // esperar y reintentar
        }

        // Mostrar en LCD y enviar por UART
        mostrar_distancia(ok, cm);
        enviar_uart_dist(ok, cm);

        _delay_ms(200); // tasa de refresco
    }
}
