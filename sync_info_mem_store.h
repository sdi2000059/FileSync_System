#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "my_inotify.h"

#define BUFFER_SIZE 2048

#define SYNC_SUCCESS 0
#define SYNC_PARTIAL 1
#define SYNC_FAILURE 2
//TODO: macro for status and sync_result 
struct sync_info_mem_store {
    char source_dir[BUFFER_SIZE];      // Source directory to be watched
    char target_dir[BUFFER_SIZE];      // Target directory (synchronization)
    int status;                        // Status (0 -> ΟΚ, 1 -> Error)
    time_t last_sync_time;             // Last synchronization time
    int active;                        // 1 -> Watched, 0 -> Not watched
    int error_count;                   // Error count
    int sync_result;                   // SUCCESS, PARTIAL, FAILURE
    int watch_descriptor;              // inotify_add_watch()
    int worker_pid ;
    struct sync_info_mem_store* next;  // Pointer to next node
};

extern struct sync_info_mem_store* head;  // Extern to be seen from fss_manager

// Functions
void add_node(const char* source, const char* target, int wd);
struct sync_info_mem_store* find_node(const char* source);
struct sync_info_mem_store* find_node_by_wd(int wd); // For Finding the watched folder
void update_node(const char* source, int status, int sync_result, time_t last_sync_time, int active, int error_count);
void delete_node(const char* source);
void cleanup_list();
void print_list();