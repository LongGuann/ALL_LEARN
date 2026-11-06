#include "myhead.h"

/*
    时间函数:    time_t time(time_t *tloc)

    进阶时间函数  char *ctime_r(const time_t *timep, char *buf)
                char *ctime(const time_t *timep)

    世界时间函数  struct tm *gmtime(const time_t *timep);
                struct tm *gmtime_r(const time_t *timep, struct tm *result);
*/

int main() {

    time_t tloc;
    time_t ret = time(&tloc);

    char timebuf[100] = {0};
    char *curTime = ctime(&ret);
    char *timecur = ctime_r(&ret, timebuf);
    struct tm *times = gmtime(&ret);

    printf("ret: %ld\ntloc: %ld\n", ret, tloc);
    printf("curTime: %s\n", curTime);
    printf("timeCur: %s\n", timecur);

    printf("年%d月%d日%d星期%d时%d分%d秒%d\n", (times->tm_year + 1900),
                                            (times->tm_mon + 1),
                                            times->tm_mday,
                                            times->tm_wday + 1,
                                            times->tm_hour,
                                            times->tm_min,
                                            times->tm_sec);

    return 0;
}