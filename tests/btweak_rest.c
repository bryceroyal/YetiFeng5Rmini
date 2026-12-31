/* What the command link (src/app/monitor.c) needs besides the BLE backend, for tests/btweak_host.c: it does nothing. */
#include "app/audiolink.h"
#include "app/monitor.h"
#include "app/remset.h"
#include "app/updater.h"
#include "app/version.h"
#include "driver/bk4819.h"
#include "driver/uart.h"

const char *REMSET_Font(const char *a) { (void)a; return 0; }
const char *REMSET_Theme(const char *a) { (void)a; return 0; }
const char *REMSET_Boot(const char *a) { (void)a; return 0; }
const char *REMSET_Command(const char *a) { (void)a; return 0; }
bool REMSET_Busy(void) { return false; }
bool UPD_Busy(void) { return false; }
bool UPD_Command(const char *a) { (void)a; return false; }
const char *VERSION_Build(void) { return "test"; }
uint32_t gAppsUptimeMs;
bool     gPicOn;
void APP_MonState(char *out, unsigned max) { (void)max; out[0] = 0; }
void APP_MonRedraw(void) { }
bool APP_MonOpen(const char *name) { (void)name; return false; }
void APP_MonKey(KEY_Code_t k, uint16_t ms) { (void)k; (void)ms; }
void AUDIO_Start(void) { }
void AUDIO_Stop(void) { }
bool AUDIO_On(void) { return false; }
unsigned AUDIO_Raw(uint8_t *out) { (void)out; return 0; }
bool AUDIO_Line(char *out) { (void)out; return false; }
void PIC_Start(void) { }
void PIC_Stop(void) { }
void PIC_All(void) { }
bool PIC_Dirty(void) { return false; }
bool PIC_NewColors(void) { return false; }
void PIC_PaletteLine(char *out) { out[0] = 0; }
bool PIC_TileLine(char *out, unsigned max, unsigned *tiles, bool small) { (void)out; (void)max; (void)tiles; (void)small; return false; }
uint16_t BK4819_ReadRegister(uint8_t reg) { (void)reg; return 0; }
void UART_Send(const uint8_t *p, uint32_t n) { (void)p; (void)n; }
uint32_t UART_SendStart(const uint8_t *p, uint32_t n) { (void)p; return n; }

