#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  uint64 before = getforkcount();

  for(int i = 0; i < 5; i++){
    int pid = fork();

    if(pid < 0){
      printf("FAIL: fork failed\n");
      exit(1);
    }

    if(pid == 0)
      exit(0);

    if(wait(0) != pid){
      printf("FAIL: wait failed\n");
      exit(1);
    }
  }

  uint64 after = getforkcount();
  uint64 difference = after - before;

  printf("Aleeza Noor - Fork Counter Test\n");
  printf("Before: %l\n", before);
  printf("After: %l\n", after);
  printf("Difference: %l\n", difference);

  if(difference >= 5){
    printf("PASS: getforkcount\n");
    exit(0);
  }

  printf("FAIL: getforkcount\n");
  exit(1);
}
