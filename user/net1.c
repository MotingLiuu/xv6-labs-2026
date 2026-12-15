#include "kernel/types.h"
#include "kernel/net.h"
#include "kernel/stat.h"
#include "user/user.h"

//
// Send a frame through TULIP
//
// confirm two things:
// 1. The host receive the Frame.
// 2. TULIP send a Transmit Complete Interrupt.
//

void
mtxone()
{
  printf("mtxone: sending one packet\n");
  uint32 dst = 0x0A000202; // 10.0.2.2
  int dport = NET_TESTS_PORT;
  char buf[5];
  buf[0] = 't';
  buf[1] = 'x';
  buf[2] = 'o';
  buf[3] = 'n';
  buf[4] = 'e';
  if(send(2003, dst, dport, buf, 5) < 0){
    printf("mtxone: send() failed\n");
  }
}

int
main(int argc, char *argv[])
{
  mtxone();
  return 0;
}
