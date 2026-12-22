#pragma once
typedef int gpio_num_t;
enum { GPIO_NUM_0 = 0 };
enum { GPIO_MODE_INPUT = 1, GPIO_MODE_OUTPUT = 2 };
enum { GPIO_PULLUP_ONLY = 1, GPIO_PULLUP_ENABLE = 1 };
int gpio_get_level(gpio_num_t); int gpio_reset_pin(gpio_num_t); int gpio_set_direction(gpio_num_t,int);
int gpio_set_pull_mode(gpio_num_t,int); int gpio_set_level(gpio_num_t,int);
