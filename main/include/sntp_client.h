#include <time.h>
void sntp_init_config();
void initialize_time();
time_t get_time_offset();
void vTaskSyncTime();