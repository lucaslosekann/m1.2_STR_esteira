#pragma once

#ifndef CONFIG_CASE
#define CONFIG_CASE 8 // default
#endif

#if CONFIG_CASE == 1
#define SCENARIO_NAME "RM_preemptive_slicing_80"
#define POLICY_RM
#define CONFIG_USE_PREEMPTION 1
#define CONFIG_USE_TIME_SLICING 1
#define CONFIG_CPU_FREQ 80
#elif CONFIG_CASE == 2
#define SCENARIO_NAME "RM_preemptive_noslicing_160"
#define POLICY_RM
#define CONFIG_USE_PREEMPTION 1
#define CONFIG_USE_TIME_SLICING 0
#define CONFIG_CPU_FREQ 160
#elif CONFIG_CASE == 3
#define SCENARIO_NAME "RM_nopreemptive_240"
#define POLICY_RM
#define CONFIG_USE_PREEMPTION 0
#define CONFIG_USE_TIME_SLICING 0
#define CONFIG_CPU_FREQ 240
#elif CONFIG_CASE == 4
#define SCENARIO_NAME "DM_preemptive_slicing_160"
#define POLICY_DM
#define CONFIG_USE_PREEMPTION 1
#define CONFIG_USE_TIME_SLICING 1
#define CONFIG_CPU_FREQ 160
#elif CONFIG_CASE == 5
#define SCENARIO_NAME "DM_preemptive_noslicing_240"
#define POLICY_DM
#define CONFIG_USE_PREEMPTION 1
#define CONFIG_USE_TIME_SLICING 0
#define CONFIG_CPU_FREQ 240
#elif CONFIG_CASE == 6
#define SCENARIO_NAME "DM_nopreemptive_80"
#define POLICY_DM
#define CONFIG_USE_PREEMPTION 0
#define CONFIG_USE_TIME_SLICING 0
#define CONFIG_CPU_FREQ 80
#elif CONFIG_CASE == 7
#define SCENARIO_NAME "CUSTOM_preemptive_slicing_240"
#define POLICY_CUSTOM
#define CONFIG_USE_PREEMPTION 1
#define CONFIG_USE_TIME_SLICING 1
#define CONFIG_CPU_FREQ 240
#elif CONFIG_CASE == 8
#define SCENARIO_NAME "CUSTOM_preemptive_noslicing_80"
#define POLICY_CUSTOM
#define CONFIG_USE_PREEMPTION 1
#define CONFIG_USE_TIME_SLICING 0
#define CONFIG_CPU_FREQ 80
#elif CONFIG_CASE == 9
#define SCENARIO_NAME "CUSTOM_nopreemptive_160"
#define POLICY_CUSTOM
#define CONFIG_USE_PREEMPTION 0
#define CONFIG_USE_TIME_SLICING 0
#define CONFIG_CPU_FREQ 160
#else
#error "CONFIG_CASE inválido (1..9)"
#endif
