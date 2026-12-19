#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  uint64 before = getsyscallcount();

  for(int i = 0; i < 20; i++)
    getpid();

  uint64 after = getsyscallcount();
  uint64 difference = after - before;

  printf("Hina Naeem - System Call Counter Test\n");
  printf("Before: %l\n", before);
  printf("After: %l\n", after);
  printf("Difference: %l\n", difference);

  if(difference >= 21){
    printf("PASS: getsyscallcount\n");
    exit(0);
  }

  printf("FAIL: getsyscallcount\n");
  exit(1);
}
