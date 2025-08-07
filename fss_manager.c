#define _POSIX_C_SOURCE 200809L  // use -D_POSIX_C_SOURCE=200809L flag during compilation IF NOT HERE.

#include <stdio.h>
#include <stdlib.h>
#include <limits.h> 
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <errno.h>
#include <sys/select.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include "my_inotify.h"
#include "worker_managment.h"


#define FSS_IN "fss_in"
#define FSS_OUT "fss_out"
#define BUFFER_SIZE 2048
#define DEFAULT_WORKER_LIMIT 5
#define SOURCES_FILE_PATH "fss_sources.txt"

int fss_in_fd = -1;
int fss_out_fd = -1;
int inotify_fd = -1;
FILE* manager_logfile = NULL;


int active_workers = 0;
int worker_limit = DEFAULT_WORKER_LIMIT;

void add_to_sources_file(const char *source_dir_input) {
    char real_source_path[PATH_MAX];
    
    if (realpath(source_dir_input, real_source_path) == NULL) {
        perror("realpath failed");
        return;
    }

    // check if already exist
    FILE *file = fopen(SOURCES_FILE_PATH, "r");
    if (file) {
        char line[PATH_MAX];
        while (fgets(line, sizeof(line), file)) {
            line[strcspn(line, "\n")] = '\0';  
            if (strcmp(line, real_source_path) == 0) {
                fclose(file);
                return; 
            }
        }
        fclose(file);
    }

    file = fopen(SOURCES_FILE_PATH, "a");
    if (!file) {
        perror("Cant open fss_sources.txt");
        return;
    }

    fprintf(file, "%s\n", real_source_path);
    fclose(file);
}

void print_timestamp(FILE *fp) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char time_str[64];
    strftime(time_str, sizeof(time_str), "[%Y-%m-%d %H:%M:%S]", t);
    fprintf(fp, "%s ", time_str);
}

void loggings(const char* source_dir, const char* target_dir, pid_t pid, const char* operation, const char* report_buffer) {
    char result[32] = "";  
    char details[2048] = "";

    // STATUS
    const char* status_ptr = strstr(report_buffer, "STATUS:");
    if (status_ptr) {
        status_ptr += strlen("STATUS:");
        while (*status_ptr == ' ') status_ptr++;  // Skip spaces

        if (strncmp(status_ptr, "SUCCESS", 7) == 0) {
            strcpy(result, "SUCCESS");
        } else if (strncmp(status_ptr, "ERROR", 5) == 0) {
            strcpy(result, "ERROR");
        } else if (strncmp(status_ptr, "PARTIAL", 7) == 0) {
            strcpy(result, "PARTIAL");
        }
    }

    // DETAILS
    const char* details_ptr = strstr(report_buffer, "DETAILS:");
    if (details_ptr) {
        details_ptr += strlen("DETAILS:");
        while (*details_ptr == ' ') details_ptr++;  

        // Copy until END 
        strncpy(details, details_ptr, sizeof(details) - 1);
        details[sizeof(details) - 1] = '\0';
        char* end_ptr = strstr(details, "EXEC_REPORT_END");
        if (end_ptr) {
            *end_ptr = '\0';  
        }
    }

    // formatting
    print_timestamp(manager_logfile);
    fprintf(manager_logfile, " [%s] [%s] [%d] [%s]\n[%s] [%s]\n",
            source_dir, target_dir, pid, operation,
            result, details);
    fflush(manager_logfile);
}

// Clean up pipew if already exist
void cleanup_pipes() {
    unlink(FSS_IN);
    unlink(FSS_OUT);
}

// Signal Handler for Ctrl+C etc.
void stop_signal(int sig) {
    printf("\nSignal %d received. Cleaning up and exiting...\n", sig);

    if (fss_in_fd != -1) close(fss_in_fd);
    if (fss_out_fd != -1) close(fss_out_fd);
    if (inotify_fd != -1) close(inotify_fd);

    cleanup_list();
    cleanup_pipes();
    if (manager_logfile != NULL) fclose(manager_logfile);
    exit(EXIT_FAILURE);
}

void sigchld_signal(int sig) {
    check_workers();
}

// Process Signal Handlers
void signal_handler() {
    struct sigaction sa;
    sa.sa_handler = stop_signal;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);  //Clean sigset_t

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction(SIGINT)");
        exit(EXIT_FAILURE);
    }

    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction(SIGTERM)");
        exit(EXIT_FAILURE);
    }

    struct sigaction sa_chld;
    sa_chld.sa_handler = sigchld_signal;
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;  // SA_RESTART: doesn;t break select, read, write, SA_NOCLDSTOP: no sigchld from SIGSTOP or pause
    sigemptyset(&sa_chld.sa_mask);

    if (sigaction(SIGCHLD, &sa_chld, NULL) == -1) {
        perror("sigaction(SIGCHLD)");
        exit(EXIT_FAILURE);
    }
}

int main(int argc, char* argv[]) {
    // For managing command line arguments
    char logfile[BUFFER_SIZE] = "";
    char config_file[BUFFER_SIZE] = "";
    int worker_limit = DEFAULT_WORKER_LIMIT;    
    fd_set read_fds;  // For select() to watch multiple file descriptors 
    int max_fd;  // Says to select() how many file descriptors has to watch. Isn't how many fd's we have but the number of the bigger fd.

    signal_handler();

    // Managing command line arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
            strncpy(logfile, argv[++i], BUFFER_SIZE - 1);
            logfile[BUFFER_SIZE - 1] = '\0';
        } else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            strncpy(config_file, argv[++i], BUFFER_SIZE - 1);
            config_file[BUFFER_SIZE - 1] = '\0';
        } else if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
            worker_limit = atoi(argv[++i]);
        } else {
            fprintf(stderr, "Invalid argument.\n");
            stop_signal(SIGTERM);
        }
    }

    // Check if command line arguments are given
    if (strlen(logfile) == 0 || strlen(config_file) == 0) {
        fprintf(stderr, "Arguments -l and -c are necessary.\n");
        stop_signal(SIGTERM);
    }

    // Open log_file 
    manager_logfile = fopen(logfile, "w");  // "w" so it creates or replaces the file not add things at the end.
    if (manager_logfile == NULL) {
        perror("Error opening log file");
        stop_signal(SIGTERM);
    }

    fprintf(manager_logfile, "fss_manager started. Log file: %s, Configuration file: %s, Worker limit: %d\n",
            logfile, config_file, worker_limit);
    fflush(manager_logfile);

    // Reading config_file
    FILE* config_fp = fopen(config_file, "r");
    if (config_fp == NULL) {
        perror("Error opening config_file");
        stop_signal(SIGTERM);
    }

    // Initialize inotify
    inotify_fd = initialize_inotify();

    char line[BUFFER_SIZE];
    while (fgets(line, sizeof(line), config_fp) != NULL) {
        char source_dir[BUFFER_SIZE];
        char target_dir[BUFFER_SIZE];
        if (sscanf(line, "%s %s", source_dir, target_dir) == 2) {
            int watch_fd = inotify_add_watch(inotify_fd, source_dir, IN_CREATE | IN_MODIFY | IN_DELETE);

            if (watch_fd == -1) {
                perror("inotify_add_watch failed");
                continue;
            }

            add_node(source_dir, target_dir, watch_fd);
            add_to_sources_file(source_dir);
            print_timestamp(stdout);
            printf("Added directory: %s -> %s\n", source_dir, target_dir);
            print_timestamp(stdout);
            printf("Monitoring started for: %s\n", source_dir);
            print_timestamp(manager_logfile);
            fprintf(manager_logfile, "Added directory: %s -> %s\n", source_dir, target_dir);
            fflush(manager_logfile);
            print_timestamp(manager_logfile);
            fprintf(manager_logfile, "Monitoring started for %s\n", source_dir);
            fflush(manager_logfile);
        }
    }
    fclose(config_fp);

    // Kill already existed pipes
    cleanup_pipes();

    // SetUp named pipes 
    if (mkfifo(FSS_IN, 0666) == -1) {  // 0666: Read and Write rights for Everyone -no execution rights
        perror("mkfifo FSS_IN");
        exit(EXIT_FAILURE);
    }

    if (mkfifo(FSS_OUT, 0666) == -1) {
        perror("mkfifo FSS_OUT");
        cleanup_pipes();
        exit(EXIT_FAILURE);
    }

    // Open pipes
    fss_in_fd = open(FSS_IN, O_RDONLY);  
    if (fss_in_fd == -1) {
        perror("open FSS_IN");
        cleanup_pipes();
        exit(EXIT_FAILURE);
    }

    fss_out_fd = open(FSS_OUT, O_WRONLY);  
    if (fss_out_fd == -1) {
        perror("open FSS_OUT");
        cleanup_pipes();
        exit(EXIT_FAILURE);
    }

    int flags = fcntl(inotify_fd, F_GETFL, 0);
    fcntl(inotify_fd, F_SETFL, flags | O_NONBLOCK);
    // Wait for fss_console
    while (1) {
        FD_ZERO(&read_fds);  // Initialize fd_set and clean all fd's
        FD_SET(fss_in_fd, &read_fds);  // Add pipe fss_in_fd to fd_set
        FD_SET(inotify_fd, &read_fds);  // Add pipe inotify_fd to fd_set

        max_fd = (fss_in_fd > inotify_fd) ? fss_in_fd : inotify_fd;

        int activity = select(max_fd + 1, &read_fds, NULL, NULL, NULL);  // max_fd + 1 bcs select() counts from 0.

        if (activity < 0) {
        	if (errno == EINTR) {
            	// continue waiting
            	continue;
        	}
        	perror("error in select");
        	break;
    	}

        if (FD_ISSET(fss_in_fd, &read_fds)) {
            char buffer[BUFFER_SIZE];
            ssize_t bytes_read = read(fss_in_fd, buffer, sizeof(buffer) - 1);

            if (bytes_read > 0) {
                buffer[bytes_read] = '\0';

                process_command(buffer);

            }else if (bytes_read == 0) {
                printf("Pipe closed by console. Waiting for reconnection...\n");
                close(fss_in_fd);  

                // Reopen pipe
                fss_in_fd = open(FSS_IN, O_RDONLY);
                if (fss_in_fd == -1) {
                    perror("error in reopening FSS_IN");
                    stop_signal(SIGTERM);
                }
                printf("Reconnected to new console.\n");

            } else if(bytes_read == -1){
                perror("read error from FSS_IN");
            }
        }

        if (FD_ISSET(inotify_fd, &read_fds)) {
            handle_inotify_events(inotify_fd);
        }
    }

    stop_signal(0); 

    return 0;
}

