#include <sys/inotify.h>
#include <stdio.h>
#include <stdlib.h>

#define BUFFER_SIZE 2048
#define EVENT_BUF_LEN (BUFFER_SIZE * (sizeof(struct inotify_event) + 16))

// return file descriptor
int initialize_inotify();

void dir_monitoring(const char* config_file, int inotify_fd);

// update sync_info_mem_store
void handle_inotify_events(int inotify_fd);
