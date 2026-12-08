/* shmem.c - the shell's state (user/sh.c struct sh_state), in the shell's own bank on the NES (user/inc/shvec.h) */
#include "shvec.h"

unsigned char sh_state_mem[SH_STATE_SIZE];
