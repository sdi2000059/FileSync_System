#include <sys/inotify.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include "sync_info_mem_store.h"
#include "my_inotify.h"

#define BUFFER_SIZE 2048
#define EVENT_SIZE (sizeof(struct inotify_event))
extern FILE* manager_logfile; 
extern int active_workers;
extern int worker_limit;

extern void extra_worker(const char*, const char*, const char*, const char*);
extern int start_worker(const char*, const char*, const char*, const char*);


// Create inotify descriptor
int initialize_inotify() {
    int fd = inotify_init();  
    if (fd == -1) {
        perror("inotify_init failed");
        exit(EXIT_FAILURE);
    }
    return fd;
}

// Adding directories monitored by config_file
void dir_monitoring(const char* config_file, int inotify_fd) {
    char source_dir[BUFFER_SIZE];
    FILE* config_fp = fopen(config_file, "r");

    if (config_fp == NULL) {
        perror("Error opening config file");
        exit(EXIT_FAILURE);
    }

    while (fgets(source_dir, sizeof(source_dir), config_fp) != NULL) {
        source_dir[strcspn(source_dir, "\n")] = '\0';

        int watch_fd = inotify_add_watch(inotify_fd, source_dir, IN_CREATE | IN_MODIFY | IN_DELETE);
        if (watch_fd == -1) {
            perror("inotify_add_watch failed");
            continue;
        }

        add_node(source_dir, source_dir, watch_fd);
    }
    fclose(config_fp);
}

void handle_inotify_events(int inotify_fd) {
    char buffer[EVENT_BUF_LEN];

    while (1) {
        ssize_t length = read(inotify_fd, buffer, EVENT_BUF_LEN);

        if (length == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // No events for now, exit loop
                break;
            } else {
                perror("read error on inotify_fd");
                return;
            }
        } else if (length == 0) {
            // Not gonna happen
            return;
        }

        int i = 0;
        while (i < length) {
            struct inotify_event* event = (struct inotify_event*)&buffer[i];

            if (event->len > 0) {
                struct sync_info_mem_store* node = find_node_by_wd(event->wd);

                if (node == NULL) {
                    i += sizeof(struct inotify_event) + event->len;  // Next event
                    continue;  
                }

                char full_path[2048];
                if (strlen(node->source_dir) + strlen(event->name) + 1 < sizeof(full_path)) {
                    snprintf(full_path, sizeof(full_path), "%s/%s", node->source_dir, event->name);
                } else {
                    i += sizeof(struct inotify_event) + event->len;  // Next event
                    continue;
                }

                time_t now = time(NULL);
                struct tm* time_info = localtime(&now);
                char time_str[100];
                strftime(time_str, sizeof(time_str), "[%Y-%m-%d %H:%M:%S]", time_info);

                if (event->mask & IN_CREATE) {
                    //fprintf(manager_logfile, "%s Created file: %s\n", time_str, full_path);
                    fflush(manager_logfile);
                    update_node(node->source_dir, 1, -1, now, 1, 0);

                    if (active_workers < worker_limit) {
                        start_worker(node->source_dir, node->target_dir, event->name, "ADDED");
                    } else {
                        extra_worker(node->source_dir, node->target_dir, event->name, "ADDED");
                        
                    }
                }

                if (event->mask & IN_MODIFY) {
                    //fprintf(manager_logfile, "%s Modified file: %s\n", time_str, full_path);
                    fflush(manager_logfile);
                    update_node(node->source_dir, 2, -1, now, 1, 0);

                    if (active_workers < worker_limit) {
                        start_worker(node->source_dir, node->target_dir, event->name, "MODIFIED");
                    } else {
                        extra_worker(node->source_dir, node->target_dir, event->name, "MODIFIED");
                        
                    }
                }
                
                if (event->mask & IN_DELETE) {
                    //fprintf(manager_logfile, "%s Deleted file: %s\n", time_str, full_path);
                    fflush(manager_logfile);
                    update_node(node->source_dir, 3, -1, now, 1, 0);

                    if (active_workers < worker_limit) {
                        start_worker(node->source_dir, node->target_dir, event->name, "DELETED");
                    } else {
                        extra_worker(node->source_dir, node->target_dir, event->name, "DELETED");
                        
                    }
                }
            }
            i += sizeof(struct inotify_event) + event->len; //  next event
        }
    }   
}
