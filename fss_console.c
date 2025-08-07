#define _POSIX_C_SOURCE 200809L  

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <time.h>

#define FSS_IN "fss_in"
#define FSS_OUT "fss_out"
#define BUFFER_SIZE 2048

int fss_in_fd = -1;
int fss_out_fd = -1;
FILE* log_file = NULL;

void stop_signal(int sig) {
    //printf("\nSignal %d received. Closing pipes and exiting...\n", sig);

    if (fss_in_fd != -1) close(fss_in_fd);
    if (fss_out_fd != -1) close(fss_out_fd);

    exit(EXIT_SUCCESS);
}

// Process Signal Handlers
void signal_handler() {
    struct sigaction sa;
    sa.sa_handler = stop_signal;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction(SIGINT)");
        exit(EXIT_FAILURE);
    }

    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction(SIGTERM)");
        exit(EXIT_FAILURE);
    }
}

int main(int argc, char* argv[]) {
    char log_file_path[BUFFER_SIZE] = "";
    char buffer[BUFFER_SIZE];
    ssize_t bytes_read;

    signal_handler();

    if (argc != 3 || strcmp(argv[1], "-l") != 0) {
        fprintf(stderr, "Usage: %s -l <console_logfile>\n", argv[0]);
        stop_signal(SIGTERM);
    }

    strncpy(log_file_path, argv[2], BUFFER_SIZE - 1);
    log_file_path[BUFFER_SIZE - 1] = '\0';

    log_file = fopen(log_file_path, "w");
    if (log_file == NULL) {
        perror("Error opening log file");
        stop_signal(SIGTERM);
    }

    // Opening pipes
    fss_in_fd = open(FSS_IN, O_WRONLY);
    if (fss_in_fd == -1) {
        perror("error in  FSS_IN");
        exit(EXIT_FAILURE);
    }


    fss_out_fd = open(FSS_OUT, O_RDONLY);  
    if (fss_out_fd == -1) {
        perror("error in FSS_OUT");
        close(fss_in_fd);
        exit(EXIT_FAILURE);
    }

    printf("fss_console connected successfully to fss_manager.\n");
    printf("Enter commands:\n");

    while (1) {
        printf("> ");
        
        if (fgets(buffer, BUFFER_SIZE, stdin) == NULL) break;

        buffer[strcspn(buffer, "\n")] = '\0';

        // Send command to fss_in pipe
        if (write(fss_in_fd, buffer, strlen(buffer)) == -1) {
            printf("error in write");
            perror("write to FSS_IN");
            continue;
        }

        time_t now;
        struct tm* time_info;
        char time_str[100];

        now = time(NULL);
        time_info = localtime(&now);
        strftime(time_str, sizeof(time_str), "[%Y-%m-%d %H:%M:%S]", time_info);

        fprintf(log_file, "%s Command %s\n", time_str, buffer);
        fflush(log_file);


        // Read from fss_manager through fss_out
        memset(buffer, 0, BUFFER_SIZE);
        bytes_read = read(fss_out_fd, buffer, BUFFER_SIZE - 1);

        if (bytes_read > 0) {
            buffer[bytes_read] = '\0';

            // On console's terminal/user
            printf("%s", buffer);
            // This gets written in log_file_path
            fprintf(log_file, "%s", buffer); 
            fflush(log_file);
        } else if (bytes_read == 0) {
            printf("Manager has shut down. Exiting console.\n");
            fprintf(log_file, "Manager has shut down. Exiting console.\n");
            fflush(log_file);
            break;  
        } else {
            perror("error in read from FSS_OUT");
        }
    }

    // Cleanup before EXIT
    close(fss_in_fd);
    close(fss_out_fd);
    fclose(log_file);

    return 0;
}

