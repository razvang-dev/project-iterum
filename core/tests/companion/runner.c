#include "test.h"
#include "log.h"
#include <stdio.h>
int g_failures,g_checks;
void check_eq(const char* file,int line,const char* name,u32 got,u32 want){
 ++g_checks;if(got!=want){++g_failures;fprintf(stderr,"%s:%d %s got %08x expected %08x\n",file,line,name,got,want);}
}
int main(void){test_battery();test_gprs();ng_log_set_level(NG_LOG_ERROR);test_jit();printf("%d companion checks, %d failures\n",g_checks,g_failures);return !!g_failures;}
