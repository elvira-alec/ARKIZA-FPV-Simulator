/*
 * Lockstep platform layer for Betaflight SITL. Replaces target/SITL/sitl.c.
 * Derived from Betaflight's sitl.c; GPL-3.0-or-later, like Betaflight.
 *
 * Differences from upstream: one thread, a virtual clock that only advances
 * when the simulator asks for it, one inherited socket instead of fixed UDP
 * ports. That makes it deterministic and lets many instances share a machine.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>

#include "platform.h"
#include "common/maths.h"
#include "drivers/io.h"
#include "drivers/dma.h"
#include "drivers/motor.h"
#include "drivers/serial.h"
#include "drivers/serial_tcp.h"
#include "drivers/system.h"
#include "drivers/pwm_output.h"
#include "drivers/light_led.h"
#include "drivers/timer.h"
#include "timer_def.h"
#include "drivers/accgyro/accgyro_virtual.h"
#include "drivers/barometer/barometer_virtual.h"
#include "cli/cli.h"
#include "config/feature.h"
#include "config/config.h"
#include "fc/runtime_config.h"
#include "fc/rc.h"
#include "flight/pid.h"
#include "flight/imu.h"
#include "scheduler/scheduler.h"
#include "pg/rx.h"
#include "pg/motor.h"
#include "rx/rx.h"
#include "lockstep_protocol.h"

uint32_t SystemCoreClock;
static uint64_t nowUs;
static uint64_t targetUs;
static uint64_t stepStartUs;
static int simFd = -1;
static const char *cliPath;
static char **savedArgv;
static bfl_request_t req;
static uint32_t lastRcSeq;
static bool rcFresh;
static timeUs_t rcFrameTime;
static bool booted;
static float motorOut[MAX_SUPPORTED_MOTORS];

#define EEPROM_ENV "BFL_EEPROM_FILE"

int targetParseArgs(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <socket-fd> [cli-file]\n", argv[0]);
        exit(2);
    }
    savedArgv = argv;
    simFd = atoi(argv[1]);
    cliPath = argc > 2 ? argv[2] : NULL;
    return 0;
}

int lockMainPID(void) { return 0; }

/* ---- clock ---- */
void systemInit(void) { SystemCoreClock = 500 * 1000000; }
uint64_t nanos64_real(void) { return nowUs * 1000; }
uint64_t micros64_real(void) { return nowUs; }
uint64_t millis64_real(void) { return nowUs / 1000; }
uint64_t micros64(void) { return nowUs; }
uint64_t millis64(void) { return nowUs / 1000; }
uint32_t micros(void) { return (uint32_t)nowUs; }
uint32_t millis(void) { return (uint32_t)(nowUs / 1000); }
int32_t clockCyclesToMicros(int32_t c) { return c; }
int32_t clockCyclesTo10thMicros(int32_t c) { return c * 10; }
int32_t clockCyclesTo100thMicros(int32_t c) { return c * 100; }
uint32_t clockMicrosToCycles(uint32_t us) { return us; }
/* The scheduler busy-waits on this, so reading it has to move time forward. */
uint32_t getCycleCounter(void) { return (uint32_t)(++nowUs); }
void microsleep(uint32_t us) { nowUs += us; }
void delayMicroseconds(uint32_t us) { nowUs += us; }
void delay(uint32_t ms) { nowUs += (uint64_t)ms * 1000; }

/* ---- simulator link ---- */
static void readFull(void *p, size_t n)
{
    uint8_t *b = p;
    while (n) {
        ssize_t r = read(simFd, b, n);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            _exit(0); /* simulator went away */
        }
        b += r; n -= r;
    }
}

static void injectSensors(void)
{
    const float t = (int64_t)(nowUs - stepStartUs) * 1e-6f;
    int16_t g[3], a[3];
    for (int i = 0; i < 3; i++) {
        const float dps = (req.gyro[i] + req.gyro_dot[i] * t) * (180.0f / M_PIf);
        g[i] = constrain(lrintf(dps * 16.4f), -32767, 32767);
        a[i] = constrain(lrintf(req.acc[i] * (256.0f / 9.80665f)), -32767, 32767);
    }
    if (virtualGyroDev) virtualGyroSet(virtualGyroDev, g[0], g[1], g[2]);
    if (virtualAccDev) virtualAccSet(virtualAccDev, a[0], a[1], a[2]);
}

static float readRc(const rxRuntimeState_t *s, uint8_t ch) { UNUSED(s); return ch < 16 ? req.rc[ch] : 1500; }
static uint8_t rcStatus(rxRuntimeState_t *s)
{
    UNUSED(s);
    if (!rcFresh) return RX_FRAME_PENDING;
    rcFresh = false;
    return RX_FRAME_COMPLETE;
}
static timeUs_t rcTime(void) { return rcFrameTime; }

/* Feed a file through the real CLI, then reboot with the saved result. */
static serialPort_t *cliDummy;
static void applyCliAndReboot(void)
{
    FILE *f = fopen(cliPath, "r");
    if (!f) { perror(cliPath); exit(2); }
    cliDummy = serTcpOpen(7, NULL, NULL, 115200, MODE_RXTX, 0);
    cliEnter(cliDummy);
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (!strchr(line, '\n')) strcat(line, "\n");
        tcpDataIn((tcpPort_t *)cliDummy, (uint8_t *)line, strlen(line));
        cliProcess();
    }
    fclose(f);
    writeEEPROM();
    systemReset();
}

/* main.c calls this once per scheduler pass. */
void delayMicroseconds_real(uint32_t us)
{
    UNUSED(us);
    if (!booted) {
        if (cliPath && !getenv(EEPROM_ENV)) applyCliAndReboot();
        booted = true;
        rxRuntimeState.channelCount = SIMULATOR_MAX_RC_CHANNELS;
        rxRuntimeState.rcReadRawFn = readRc;
        rxRuntimeState.rcFrameStatusFn = rcStatus;
        rxRuntimeState.rcFrameTimeUsFn = rcTime;
        rxRuntimeState.rxProvider = RX_PROVIDER_UDP;
        targetUs = stepStartUs = nowUs;
    }
    nowUs += 10;
    while (nowUs >= targetUs) {
        static bool first = true;
        if (!first) {
            bfl_reply_t r;
            memset(&r, 0, sizeof r);
            r.magic = BFL_MAGIC;
            r.armed = ARMING_FLAG(ARMED) ? 1 : 0;
            r.arming_disable_flags = getArmingDisableFlags();
            r.mode_flags = flightModeFlags;
            for (int i = 0; i < 4; i++) r.motor[i] = motorOut[i];
            for (int i = 0; i < 3; i++) { r.iterm[i] = pidData[i].I; r.setpoint[i] = getSetpointRate(i); }
            r.attitude[0] = attitude.values.roll / 10.0f;
            r.attitude[1] = attitude.values.pitch / 10.0f;
            if (send(simFd, &r, sizeof r, MSG_NOSIGNAL) != (ssize_t)sizeof r) _exit(0);
        }
        first = false;
        readFull(&req, sizeof req);
        if (req.magic != BFL_MAGIC) { fprintf(stderr, "[SITL] bad magic\n"); _exit(3); }
        stepStartUs = targetUs;
        targetUs += req.dt_us;
        if (req.rc_seq != lastRcSeq) { lastRcSeq = req.rc_seq; rcFresh = true; rcFrameTime = nowUs; }
    }
    injectSensors();
}

/* ---- reset: carry the EEPROM image across an exec ---- */
void systemReset(void)
{
    char path[] = "/tmp/bfl_eeprom_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0 || write(fd, eepromData, EEPROM_SIZE) != EEPROM_SIZE) { perror("eeprom"); exit(2); }
    close(fd);
    setenv(EEPROM_ENV, path, 1);
    execv("/proc/self/exe", savedArgv);
    perror("execv");
    exit(2);
}
void systemResetToBootloader(bootloaderRequestType_e t) { UNUSED(t); exit(0); }

void FLASH_Unlock(void)
{
    static bool loaded = false;
    const char *p = getenv(EEPROM_ENV);
    if (loaded || !p) return;
    loaded = true;
    FILE *f = fopen(p, "r");
    if (!f) return;
    if (fread(eepromData, 1, EEPROM_SIZE, f) != EEPROM_SIZE) fprintf(stderr, "[SITL] short eeprom\n");
    fclose(f);
    unlink(p);
}
void FLASH_Lock(void) {}
FLASH_Status FLASH_ErasePage(uintptr_t a) { UNUSED(a); return FLASH_COMPLETE; }
FLASH_Status FLASH_ProgramWord(uintptr_t addr, uint32_t value)
{
    if (addr >= (uintptr_t)eepromData && addr < (uintptr_t)ARRAYEND(eepromData)) *((uint32_t *)addr) = value;
    return FLASH_COMPLETE;
}

/* ---- motors ---- */
pwmOutputPort_t motors[MAX_SUPPORTED_MOTORS];
static motorDevice_t motorPwmDevice;
pwmOutputPort_t *pwmGetMotors(void) { return motors; }
static float fromExternal(uint16_t v) { return (float)v; }
static uint16_t toExternal(float v) { return (uint16_t)v; }
static void motDisable(void) { motorPwmDevice.enabled = false; memset(motorOut, 0, sizeof motorOut); }
static bool motEnable(void) { motorPwmDevice.enabled = true; return true; }
static void motWrite(uint8_t i, float v) { if (i < MAX_SUPPORTED_MOTORS) motorOut[i] = constrainf((v - 1000.0f) / 1000.0f, 0, 1); }
static void motWriteInt(uint8_t i, uint16_t v) { motWrite(i, v); }
static void motComplete(void) {}
bool pwmIsMotorEnabled(uint8_t i) { return motors[i].enabled; }
static motorDevice_t motorPwmDevice = {
    .vTable = {
        .postInit = motorPostInitNull,
        .convertExternalToMotor = fromExternal,
        .convertMotorToExternal = toExternal,
        .enable = motEnable,
        .disable = motDisable,
        .isMotorEnabled = pwmIsMotorEnabled,
        .decodeTelemetry = motorDecodeTelemetryNull,
        .write = motWrite,
        .writeInt = motWriteInt,
        .updateComplete = motComplete,
        .shutdown = motDisable,
    }
};
motorDevice_t *motorPwmDevInit(const motorDevConfig_t *c, uint16_t idle, uint8_t n, bool unsynced)
{
    UNUSED(c); UNUSED(idle); UNUSED(unsynced);
    for (int i = 0; i < MAX_SUPPORTED_MOTORS && i < n; i++) motors[i].enabled = true;
    motorPwmDevice.count = n;
    motorPwmDevice.initialized = true;
    motorPwmDevice.enabled = false;
    return &motorPwmDevice;
}
void servoDevInit(const servoDevConfig_t *c) { UNUSED(c); }
void pwmWriteServo(uint8_t i, float v) { UNUSED(i); UNUSED(v); }

/* ---- stubs ---- */
void timerInit(void) {}
void failureMode(failureMode_e m) { fprintf(stderr, "[SITL] failureMode %d\n", m); exit(4); }
void indicateFailure(failureMode_e m, int n) { UNUSED(n); fprintf(stderr, "[SITL] failure %d\n", m); }
uint16_t adcGetChannel(uint8_t c) { UNUSED(c); return 0; }
char _estack;
char _Min_Stack_Size;
void IOConfigGPIO(IO_t io, ioConfig_t cfg) { UNUSED(io); UNUSED(cfg); }
void spektrumBind(rxConfig_t *c) { UNUSED(c); }
void debugInit(void) {}
void unusedPinsInit(void) {}
void IOHi(IO_t io) { UNUSED(io); }
void IOLo(IO_t io) { UNUSED(io); }
