#include "sync_info_mem_store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct sync_info_mem_store* head = NULL;  // Start

// Add 
void add_node(const char* source, const char* target, int wd) {
    struct sync_info_mem_store* new_node = (struct sync_info_mem_store*)malloc(sizeof(struct sync_info_mem_store));
    if (!new_node) {
        fprintf(stderr, "Error: Failed to allocate memory.\n");
        return;
    }

    strncpy(new_node->source_dir, source, BUFFER_SIZE - 1);
    strncpy(new_node->target_dir, target, BUFFER_SIZE - 1);
    new_node->source_dir[BUFFER_SIZE - 1] = '\0';
    new_node->target_dir[BUFFER_SIZE - 1] = '\0';
    new_node->status = 0;
    new_node->sync_result = -1;
    new_node->last_sync_time = time(NULL);
    new_node->active = 0;
    new_node->error_count = 0;
    new_node->watch_descriptor = wd;
    new_node->worker_pid = -1;
    new_node->next = head;

    head = new_node;
}

// search node in list
struct sync_info_mem_store* find_node(const char* source) {
    struct sync_info_mem_store* current = head;
    while (current != NULL) {
        if (strcmp(current->source_dir, source) == 0) {
            return current;
        }
        current = current->next;
    }
    return NULL;
}

struct sync_info_mem_store* find_node_by_wd(int wd) {
    struct sync_info_mem_store* current = head;
    
    while (current != NULL) {
        if (current->watch_descriptor == wd) {
            return current;
        }
        current = current->next;
    }
    return NULL;
}


// Update node in list
void update_node(const char* source, int status, int sync_result, time_t last_sync_time, int active, int error_count) {  //TODO sync_result make macro = -1 
    struct sync_info_mem_store* node = find_node(source);
    if (node == NULL) {
        printf("Directory %s  not found in list.\n", source);
        return;
    }

    //node->status = status;
    if (status != -1)
    node->status = status;

    if (sync_result != -1)
        node->sync_result = sync_result;

    node->last_sync_time = last_sync_time;
    node->active = active;
    node->error_count = error_count;

}

// Delete node
void delete_node(const char* source) {
    struct sync_info_mem_store* current = head;
    struct sync_info_mem_store* previous = NULL;

    while (current != NULL) {
        if (strcmp(current->source_dir, source) == 0) {
            if (previous == NULL) {
                head = current->next;
            } else {
                previous->next = current->next;
            }
            free(current);
            return;
        }
        previous = current;
        current = current->next;
    }
    printf("Directory %s not found in list.\n", source);
}

// Cleaup List
void cleanup_list() {
    struct sync_info_mem_store* current = head;
    while (current != NULL) {
        struct sync_info_mem_store* temp = current;
        current = current->next;
        free(temp);
    }
    head = NULL;
    printf("List cleaned succesfully.\n");
}

// Print all nodes in the list
void print_list() {
    struct sync_info_mem_store* current = head;
    if (!current) {
        printf("List is empty.\n");
        return;
    }

    while (current != NULL) {
        printf("Directory: %s -> %s\n", current->source_dir, current->target_dir);
        printf("Status: %d\n", current->status);
        printf("Last Syn: %s", ctime(&(current->last_sync_time)));
        printf("Active: %d\n", current->active);
        printf("Error Count: %d\n", current->error_count);

        const char *result_str = "UNKNOWN";
        if (current->sync_result == 0) result_str = "SUCCESS";
        else if (current->sync_result == 1) result_str = "PARTIAL";
        else if (current->sync_result == 2) result_str = "FAILURE";

        printf("Last Sync Result: %s\n", result_str);
        printf("Watch Descriptor: %d\n", current->watch_descriptor);
        current = current->next;
    }
}
