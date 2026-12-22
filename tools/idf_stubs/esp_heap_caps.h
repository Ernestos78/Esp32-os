#pragma once
#include <stddef.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
#define MALLOC_CAP_DMA 8
void* heap_caps_malloc(size_t,int); void heap_caps_free(void*); void* heap_caps_calloc(size_t,size_t,int); void* heap_caps_realloc(void*,size_t,int); void* heap_caps_aligned_alloc(size_t,size_t,int);
size_t heap_caps_get_free_size(int); size_t heap_caps_get_total_size(int); size_t heap_caps_get_minimum_free_size(int); size_t heap_caps_get_largest_free_block(int);
