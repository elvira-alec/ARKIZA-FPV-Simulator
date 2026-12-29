/* Wire protocol between the simulator and the Betaflight SITL process.
 * One request, one reply, over an inherited stream socket. Same-machine only,
 * so native endianness and struct layout are fine. */
#pragma once
#include <stdint.h>
#define BFL_MAGIC 0x4c464201u
typedef struct {
    uint32_t magic;
    uint32_t dt_us;       /* virtual time to advance */
    uint32_t rc_seq;      /* changes when a new RC frame has arrived */
    float gyro[3];        /* rad/s, body x-forward y-left z-up */
    float gyro_dot[3];    /* rad/s^2, used to extrapolate inside the step */
    float acc[3];         /* specific force, m/s^2, same axes */
    uint16_t rc[16];      /* AETR + aux, 1000..2000 us */
} bfl_request_t;
typedef struct {
    uint32_t magic;
    uint32_t armed;
    uint32_t arming_disable_flags;
    uint32_t mode_flags;
    float motor[4];       /* 0..1, Betaflight motor order */
    float iterm[3];
    float setpoint[3];    /* deg/s */
    float attitude[2];    /* estimated roll, pitch in degrees (pitch nose-down positive) */
} bfl_reply_t;
