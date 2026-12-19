#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  uint64 before = getschedcount();

  for(int i = 0; i < 10; i++){
    if(sleep(1) < 0){
      printf("FAIL: sleep failed\n");
      exit(1);
    }
  }

  uint64 after = getschedcount();
  uint64 difference = after - before;

  printf("Ayesha Khan - Scheduler Counter Test\n");
  printf("Before: %l\n", before);
  printf("After: %l\n", after);
  printf("Difference: %l\n", difference);

  if(difference >= 10){
    printf("PASS: getschedcount\n");
    exit(0);
  }

  printf("FAIL: getschedcount\n");
  exit(1);
}
