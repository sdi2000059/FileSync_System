#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <limits.h>
#include <errno.h>
#include "worker_managment.h"   

WorkerInfo* worker_list_head = NULL;
Syncing* queue_head = NULL;
Syncing* queue_tail = NULL;

void add_infos(pid_t pid, const char* source_dir) {
    WorkerInfo* new_worker = malloc(sizeof(WorkerInfo));
    new_worker->pid = pid;
    strncpy(new_worker->source_dir, source_dir, PATH_MAX);
    new_worker->next = worker_list_head;
    worker_list_head = new_worker;
}

void rm_infos(pid_t pid) {
    WorkerInfo* current = worker_list_head;
    WorkerInfo* prev = NULL;

    while (current != NULL) {
        if (current->pid == pid) {
            struct sync_info_mem_store* node = find_node(current->source_dir);
            if (node != NULL) {
                update_node(node->source_dir, -1, -1, time(NULL), 0, node->error_count);
            } else {
                printf("Error Node not found for pid %d and source %s!\n", pid, current->source_dir);
            }

            if (prev == NULL) {
                worker_list_head = current->next;
            } else {
                prev->next = current->next;
            }
            free(current);
            return;
        }
        prev = current;
        current = current->next;
    }
    printf("Error in rm_infos: Worker with pid %d not found in worker_list!\n", pid);
}

void extra_worker(const char* src, const char* tgt, const char* file, const char* op) {
    Syncing* task = malloc(sizeof(Syncing));
    strncpy(task->source, src, PATH_MAX);
    strncpy(task->target, tgt, PATH_MAX);
    strncpy(task->filename, file, PATH_MAX);
    strncpy(task->operation, op, sizeof(task->operation));
    task->next = NULL;

    if (queue_tail) {
        queue_tail->next = task;
        queue_tail = task;
    } else {
        queue_head = queue_tail = task;
    }
}

Syncing* minus_worker() {
    if (!queue_head) return NULL;
    Syncing* task = queue_head;
    queue_head = queue_head->next;
    if (!queue_head) queue_tail = NULL;
    return task;
}

int start_worker(const char *source_dir, const char *target_dir, const char *filename, const char *operation) {
    int pipe_fd[2];
    if (pipe(pipe_fd) == -1) {
        perror("error in pipe");
        return;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("Error in fork");
        close(pipe_fd[0]);
        close(pipe_fd[1]);
        return;
    }

    if (pid == 0) { //  Child

        close(pipe_fd[0]); // Close pipe's read end 

        if (dup2(pipe_fd[1], STDOUT_FILENO) == -1) {
            perror("dup2 failed for child");
            exit(EXIT_FAILURE);
        }
        close(pipe_fd[1]); //  STDOUT_FILENO is now the pipe_fd[1] so it is not needed

        execlp("./worker_process", "worker_process", source_dir, target_dir, filename, operation, (char *)NULL);

        const char *fail_msg = "STATUS: FAILURE\nERRORS:\n- Worker exec failed\nEXEC_REPORT_END\n";
        write(STDOUT_FILENO, fail_msg, strlen(fail_msg));
        perror("exec failed for child");
        exit(EXIT_FAILURE);
    } else {  // Parent
        close(pipe_fd[1]); // Close pipe's write end
        add_infos(pid, source_dir);

        char real_source[PATH_MAX];
        if (realpath(source_dir, real_source) == NULL) {
            perror("realpath failed for source_dir in config sync");
            exit(EXIT_FAILURE);
        }

        struct sync_info_mem_store* node = find_node(source_dir);  
        if (node != NULL) {
            node->worker_pid = pid;    
            node->active = 1;
        } else {
            fprintf(stderr, "Error: could not find node for source dir: %s\n", source_dir);
        }

        active_workers++;

        char report_buffer[8192];  
        size_t report_len = 0;
        ssize_t n;

        while ((n = read(pipe_fd[0], report_buffer + report_len, sizeof(report_buffer) - report_len - 1)) > 0) {
            report_len += n;
            report_buffer[report_len] = '\0';  
            if (strstr(report_buffer, "EXEC_REPORT_END")) {
                break;  
            }
        }

        close(pipe_fd[0]);

        loggings(source_dir, target_dir, pid, operation, report_buffer);

        return 0;
    }
}

void check_workers() {
    int status;
    pid_t pid;

    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        if (active_workers > 0) active_workers--;
        else active_workers = 0;

        rm_infos(pid);

        // If there is a task in queue we start it
        Syncing* task = minus_worker();
        if (task) {
            if (start_worker(task->source, task->target, task->filename, task->operation) == 0) {
            }
            free(task);
        }
    }
}