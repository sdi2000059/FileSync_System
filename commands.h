#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <limits.h>

#include "worker_managment.h"
#include "my_inotify.h"

extern fss_in_fd ;
extern fss_out_fd ;
//extern FILE *sources_file;

void process_command(const char* command);