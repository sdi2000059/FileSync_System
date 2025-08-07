#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <time.h>
#include <signal.h>
#include <sys/wait.h>
#include <limits.h>
#include "commands.h"
#include "my_inotify.h"

void process_command(const char* command) {
    char source[BUFFER_SIZE];
    char target[BUFFER_SIZE];
    time_t now;
    struct tm* time_info;
    char time_str[100];

    now = time(NULL);
    time_info = localtime(&now);
    strftime(time_str, sizeof(time_str), "[%Y-%m-%d %H:%M:%S]", time_info);

    if (sscanf(command, "add %s %s", source, target) == 2) {
        char real_source[PATH_MAX];
        char real_target[PATH_MAX];

        if (realpath(source, real_source) == NULL) {
            perror("error in realpath source");
            write(fss_out_fd, "Invalid source path.\n", 22);
            fflush(stdout);
            return;
        }
        
        if (realpath(target, real_target) == NULL) {
            perror("error in realpath target");
            write(fss_out_fd, "Invalid target path.\n", 22);
            fflush(stdout);
            return;
        }

        struct sync_info_mem_store* node = find_node(real_source);

        if (node != NULL) {
            if (node->watch_descriptor != -1/*node->active == 1*/) {
                printf("%s Already in queue: %s\n", time_str, real_source);

                char msg[BUFFER_SIZE];
                snprintf(msg, sizeof(msg), "%s Already in queue: %s\n", time_str, real_source);
                printf("%s", msg);
                write(fss_out_fd, msg, strlen(msg));
                fflush(stdout);
                return;
            } else {
                // It was stopped
                int wd = inotify_add_watch(inotify_fd, real_source, IN_CREATE | IN_MODIFY | IN_DELETE);
                if (wd == -1) {
                    perror("inotify_add_watch failed");
                    return;
                }
                update_node(real_source, -1, -1, time(NULL), 1, node->error_count);
                node->active = 1;
                node->status = 0; 
                node->watch_descriptor = wd;  
                printf("%s Monitoring restarted for: %s\n", time_str, real_source);

                char msg_restart[BUFFER_SIZE];
                snprintf(msg_restart, sizeof(msg_restart), "%s Monitoring restarted for: %s\n", time_str, real_source);
                write(fss_out_fd, msg_restart, strlen(msg_restart));
                fflush(stdout);
                return;
            }
        }

        // New node in list
        int wd = inotify_add_watch(inotify_fd, real_source, IN_CREATE | IN_MODIFY | IN_DELETE);
        if (wd == -1) {
            perror("inotify_add_watch failed");
            return;
        }

        add_node(real_source, real_target, wd);
        add_to_sources_file(real_source);
        struct sync_info_mem_store* new_node = find_node(real_source);
        if (new_node != NULL) {
            new_node->active = 1;            // Monitoring active
            new_node->status = 0;            // No sync in progress yet
        }

        char msg1[BUFFER_SIZE];
        snprintf(msg1, sizeof(msg1), "%s Added directory: %.900s -> %.900s\n", time_str, real_source, real_target);
        
        char msg2[BUFFER_SIZE];
        snprintf(msg2, sizeof(msg2), "%s Monitoring started for %.900s\n", time_str, real_source);
        
        // One message for right print on console
        char full_msg[BUFFER_SIZE * 2];  // for big paths
        snprintf(full_msg, sizeof(full_msg), "%s%s", msg1, msg2);
        
        // On manager's terminal
        printf("%s", full_msg);

        if (active_workers < worker_limit) {
            if (start_worker(real_source, real_target, "ALL", "FULL") == 0) {
            }
        } else {
            extra_worker(real_source, real_target, "ALL", "FULL");
            printf("%s Worker limit reached. Task enqueued: %s -> %s\n", time_str, real_source, real_target);
            fprintf(manager_logfile, "%s Worker limit reached. Task enqueued: %s -> %s\n", time_str, real_source, real_target);
            fflush(manager_logfile);
        }        
        
        // On manager's log
        fprintf(manager_logfile, "%s", full_msg);
        fflush(manager_logfile);
        
        // To fss_console 
        write(fss_out_fd, full_msg, strlen(full_msg));
        fflush(stdout);
        
    } 
    else if (sscanf(command, "cancel %s", source) == 1) {
        char real_source[PATH_MAX];
        if (realpath(source, real_source) == NULL) {
            perror("error inrealpath source");
            write(fss_out_fd, "Invalid source path.\n", 22);
            fflush(stdout);
            return;
        }

        struct sync_info_mem_store* node = find_node(real_source);

        if (node == NULL ) { // Not in List
            char msg[BUFFER_SIZE];
            snprintf(msg, sizeof(msg), "%s Directory not monitored: %s\n", time_str, real_source);
            printf("%s", msg);
            write(fss_out_fd, msg, strlen(msg)); 
            fflush(stdout); 
            return;
        }

        // Remove monitoring with inotify_rm_watch
        if (inotify_rm_watch(inotify_fd, node->watch_descriptor) == -1) {
            perror("inotify_rm_watch failed");
        }
        node->watch_descriptor = -1; 
        node->active = 0;                      // Monitoring stopped
        node->status = 0;                      // No sync in progress
        update_node(real_source, -1, -1, time(NULL), 0, node->error_count);
        node->worker_pid = -1;
        
        char msg[BUFFER_SIZE * 2];
        snprintf(msg, sizeof(msg), "%s Monitoring stopped for %s\n", time_str, real_source);

        printf("%s", msg);
        fprintf(manager_logfile, "%s", msg);
        fflush(manager_logfile);

        write(fss_out_fd, msg, strlen(msg));
        fflush(stdout);
    } 
    else if (sscanf(command, "status %s", source) == 1) {
        char real_source[PATH_MAX];
        if (realpath(source, real_source) == NULL) {
            perror("error in realpath source");
            write(fss_out_fd, "Invalid source path.\n", 22);
            fflush(stdout);
            return;
        }
        struct sync_info_mem_store* node = find_node(real_source);

        printf("%s Status requested for %s\n", time_str, real_source);
    
        if (node == NULL || node->watch_descriptor == -1) {
            char msg1[BUFFER_SIZE];
            snprintf(msg1, sizeof(msg1), "%s Directory not monitored: %s\n", time_str, real_source);
            
            write(fss_out_fd, msg1, strlen(msg1));
            fflush(stdout);
            return;
        }
    
        char* last_sync_str = ctime(&(node->last_sync_time));
        last_sync_str[strcspn(last_sync_str, "\n")] = '\0';  
        
        char* status_str;

        if (node->watch_descriptor != -1) {
            if (node->status == 1) {
                status_str = "Sync In Progress";
            } else {
                status_str = "Active";
            }
        } else {
            status_str = "Not Active";
        }
        
        char full_msg[BUFFER_SIZE];
        snprintf(full_msg, sizeof(full_msg),
        "%s Status requested for %s\n"
        "Directory: %s\n"
        "Target: %s\n"
        "Last Sync: %s\n"
        "Errors: %d\n"
        "Status: %s\n",
        time_str,
        real_source,
        node->source_dir,
        node->target_dir,
        last_sync_str,
        node->error_count,
        status_str);  
        
        printf("%s", full_msg);               // On managers terminal
        write(fss_out_fd, full_msg, strlen(full_msg));  // To console
        fflush(stdout);
    }
    else if (sscanf(command, "sync %s", source) == 1) {
        char real_source[PATH_MAX];
        char msg[BUFFER_SIZE];

        if (realpath(source, real_source) == NULL) {
            perror("error in realpath source");
            write(fss_out_fd, "Invalid source path.\n", 22);
            fflush(stdout);
            return;
        }

        struct sync_info_mem_store* node = find_node(real_source);
        if (node == NULL) {
            print_timestamp(stdout);
            printf("Directory not found in memory list: %s\n", real_source);
            snprintf(msg, sizeof(msg), "Directory not found in memory list: %s\n", real_source);
            write(fss_out_fd, msg, strlen(msg));
            fflush(stdout);
            return;
        }

        // has been added through config or with add command but is either canceled or no worker works on it
        if (node->watch_descriptor == -1) {
            int wd = inotify_add_watch(inotify_fd, real_source, IN_CREATE | IN_MODIFY | IN_DELETE);
            if (wd == -1) {
                perror("inotify_add_watch failed");
                return;
            }
            node->watch_descriptor = wd;

            update_node(real_source, -1, -1, time(NULL), 1, node->error_count);
            node->active = 1;
            print_timestamp(stdout);
            printf("Started monitoring for %s\n", real_source);
            snprintf(msg, sizeof(msg), "%s Started monitoring for %s\n", time_str, real_source);
            write(fss_out_fd, msg, strlen(msg));
            fflush(stdout);
            print_timestamp(manager_logfile);
            fprintf(manager_logfile, "Started monitoring for %s\n", real_source);
            fflush(manager_logfile);
            return;
        }

        if (node->status == 1) { // active
            print_timestamp(stdout);
            printf("Sync already in progress %s\n", real_source);
            snprintf(msg, sizeof(msg), "Sync already in progress %s\n", real_source);
            write(fss_out_fd, msg, strlen(msg));
            fflush(stdout);
            return;
        }

        print_timestamp(stdout);
        printf("Syncing directory: %s -> %s\n", node->source_dir, node->target_dir);
        char msg_start[BUFFER_SIZE];
        snprintf(msg_start, sizeof(msg_start), "%s Syncing directory: %s -> %s\n", time_str, node->source_dir, node->target_dir);
        write(fss_out_fd, msg_start, strlen(msg_start)); 
        fflush(stdout);
        print_timestamp(manager_logfile);
        fprintf(manager_logfile, "Syncing directory: %s -> %s\n", node->source_dir, node->target_dir);
        fflush(manager_logfile);

        if (active_workers < worker_limit) {
            if (start_worker(node->source_dir, node->target_dir, "ALL", "FULL") == 0) {
                node->status = 1;               // Sync in progress
            }
        } else {
            extra_worker(node->source_dir, node->target_dir, "ALL", "FULL");
            //node->active = 1;
            print_timestamp(stdout);
            printf("Worker limit reached. Task enqueued: %s -> %s\n", node->source_dir, node->target_dir);
            print_timestamp(manager_logfile);
            fprintf(manager_logfile, "Worker limit reached. Task enqueued: %s -> %s\n", node->source_dir, node->target_dir);
            fflush(manager_logfile);
        }
    }
    else if (strcmp(command, "shutdown") == 0) {
        print_timestamp(stdout);
        printf("Shutting down manager...\n");
        print_timestamp(manager_logfile);
        fprintf(manager_logfile, "Shutting down manager...\n");
        fflush(manager_logfile);
    
        print_timestamp(stdout);
        printf("Waiting for all active workers to finish.\n");
        print_timestamp(manager_logfile);
        fprintf(manager_logfile, "Waiting for all active workers to finish.\n");
        fflush(manager_logfile);
    
        while (active_workers > 0) {
            check_workers();
            usleep(100000);  
        }
    
        print_timestamp(stdout);
        printf("Processing remaining queued tasks.\n");
        print_timestamp(manager_logfile);
        fprintf(manager_logfile, "Processing remaining queued tasks.\n");
        fflush(manager_logfile);
    
        while (queue_head != NULL) {
            Syncing* task = minus_worker();
            if (task != NULL) {
                if (start_worker(task->source, task->target, task->filename, task->operation) == 0) {
                    while (active_workers > 0) {  
                        check_workers();
                        usleep(100000);
                    }
                }
                free(task);
            }
        }
    
        print_timestamp(stdout);
        printf("Manager shutdown complete.\n");
        print_timestamp(manager_logfile);
        fprintf(manager_logfile, "Manager shutdown complete.\n");
        fflush(manager_logfile);
    
        // Clean worker info:
        WorkerInfo* current = worker_list_head;
        while (current != NULL) {
            WorkerInfo* temp = current;
            current = current->next;
            free(temp);
        }
        worker_list_head = NULL;

        fclose(manager_logfile);
        close(fss_in_fd);
        close(fss_out_fd);
        close(inotify_fd);
        cleanup_list();
        cleanup_pipes();
        exit(0);
    }
    else if(strcmp(command, "\n") == 0) {
        printf("%s Invalid command format.\n", time_str);
        write(fss_out_fd, "Invalid command. Please enter a valid command.\n", 48);
        fflush(stdout);
    }
    else{
        printf("%s Invalid command format.\n", time_str);
        write(fss_out_fd, "Invalid command. Please enter a valid command.\n", 48);
        fflush(stdout);
    }
        
}