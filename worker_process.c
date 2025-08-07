#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>

#define INITIAL_BUFFER_SIZE 1024
#define BUFFER_STEP 512
#define PATH_MAX 4096

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} DynamicBuffer;

void init_buffer(DynamicBuffer *buf) {
    buf->capacity = INITIAL_BUFFER_SIZE;
    buf->length = 0;
    buf->data = malloc(buf->capacity);
    if (!buf->data) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    buf->data[0] = '\0';
}

void reg_to_buf(DynamicBuffer *buf, const char *line) {
    size_t len = strlen(line);
    if (buf->length + len + 1 >= buf->capacity) {
        size_t new_capacity = buf->capacity + len + BUFFER_STEP;
        char *new_data = realloc(buf->data, new_capacity);
        if (!new_data) {
            perror("realloc");
            exit(EXIT_FAILURE);
        }
        buf->data = new_data;
        buf->capacity = new_capacity;
    }
    strcpy(buf->data + buf->length, line);
    buf->length += len;
}

void free_buffer(DynamicBuffer *buf) {
    free(buf->data);
}

int copy(const char *src_dir, const char *dst_dir, const char *filename,
         DynamicBuffer *errors, int *copied, int *skipped) {

    mkdir(dst_dir, 0755);

    if (strcmp(filename, "ALL") == 0) {
        DIR *dir = opendir(src_dir);
        if (!dir) {
            char msg[512];
            snprintf(msg, sizeof(msg), "- Cannot open directory %s: %s\n", src_dir, strerror(errno));
            reg_to_buf(errors, msg);
            return -1;
        }

        struct dirent *entry;
        while ((entry = readdir(dir)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)  // Ignore so we don't have problems
                continue;

            if (copy(src_dir, dst_dir, entry->d_name, errors, copied, skipped) != 0)
                (*skipped)++;
        }

        closedir(dir);
        return 0;
    }

    char src_path[PATH_MAX];
    char dst_path[PATH_MAX];
    snprintf(src_path, sizeof(src_path), "%s/%s", src_dir, filename);
    snprintf(dst_path, sizeof(dst_path), "%s/%s", dst_dir, filename);

    struct stat st;
    if (stat(src_path, &st) == -1 || !S_ISREG(st.st_mode)) {
        char msg[512];
        snprintf(msg, sizeof(msg), "- Cannot access file %s: %s\n", src_path, strerror(errno));
        reg_to_buf(errors, msg);
        (*skipped)++;
        return -1;
    }

    int src_fd = open(src_path, O_RDONLY);
    if (src_fd == -1) {
        char msg[512];
        snprintf(msg, sizeof(msg), "- Cannot open %s: %s\n", src_path, strerror(errno));
        reg_to_buf(errors, msg);
        return -1;
    }

    int dst_fd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (dst_fd == -1) {
        char msg[512];
        snprintf(msg, sizeof(msg), "- Cannot create %s: %s\n", dst_path, strerror(errno));
        reg_to_buf(errors, msg);
        close(src_fd);
        return -1;
    }

    char buffer[4096];
    ssize_t bytes;
    while ((bytes = read(src_fd, buffer, sizeof(buffer))) > 0) {
        if (write(dst_fd, buffer, bytes) != bytes) {
            char msg[512];
            snprintf(msg, sizeof(msg), "- Write error on %s: %s\n", dst_path, strerror(errno));
            reg_to_buf(errors, msg);
            close(src_fd);
            close(dst_fd);
            return -1;
        }
    }

    if (bytes == -1) {
        char msg[512];
        snprintf(msg, sizeof(msg), "- Read error on %s: %s\n", src_path, strerror(errno));
        reg_to_buf(errors, msg);
    }

    close(src_fd);
    close(dst_fd);

    (*copied)++;
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s <source_dir> <target_dir> <filename> <operation>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *source_dir = argv[1];
    const char *target_dir = argv[2];
    const char *filename   = argv[3];
    const char *operation  = argv[4];

    char real_source[PATH_MAX];
    char real_target[PATH_MAX];

    if (realpath(source_dir, real_source) == NULL) {
        perror("realpath (source_dir)");
        exit(EXIT_FAILURE);
    }

    if (realpath(target_dir, real_target) == NULL) {
        // if target file doesnt exist yet we keep it as it is
        strncpy(real_target, target_dir, PATH_MAX);
    }

    int files_copied = 0;
    int files_skipped = 0;
    int had_errors = 0;

    DynamicBuffer errors;
    init_buffer(&errors);

    if (strcmp(operation, "FULL") == 0) {
        if (copy(real_source, real_target, filename, &errors, &files_copied, &files_skipped) != 0) {
            had_errors = 1;
        } else if (files_skipped > 0) {
            had_errors = 1;
        }
    }else if (strcmp(operation, "ADDED") == 0 || strcmp(operation, "MODIFIED") == 0) {
        if (copy(real_source, real_target, filename, &errors, &files_copied, &files_skipped) != 0) {
            had_errors = 1;
        }
    
    }else if (strcmp(operation, "DELETED") == 0) {
        char target_path[PATH_MAX];
        snprintf(target_path, sizeof(target_path), "%s/%s", real_target, filename);
    
        if (unlink(target_path) == -1) {
            char msg[512];
            snprintf(msg, sizeof(msg), "- Cannot delete %s: %s\n", target_path, strerror(errno));
            reg_to_buf(&errors, msg);
            had_errors = 1;
        } else {
            files_copied++; 
        }
    
    }else {
        reg_to_buf(&errors, "- Invalid operation specified\n");
        had_errors = 1;
    }

    // report
    DynamicBuffer report;
    init_buffer(&report);

    reg_to_buf(&report, "EXEC_REPORT_START\n");

    if (had_errors && files_copied > 0) {
        reg_to_buf(&report, "STATUS: PARTIAL\n");
    } else if (had_errors) {
        reg_to_buf(&report, "STATUS: FAILURE\n");
    } else {
        reg_to_buf(&report, "STATUS: SUCCESS\n");
    }

    char summary[128];
    snprintf(summary, sizeof(summary), "DETAILS: %d files copied, %d skipped", files_copied, files_skipped);
    reg_to_buf(&report, summary);

    if (had_errors) {
        reg_to_buf(&report, "ERRORS:\n");
        reg_to_buf(&report, errors.data);
    }

    reg_to_buf(&report, "EXEC_REPORT_END\n");

    write(STDOUT_FILENO, report.data, report.length);

    free_buffer(&report);
    free_buffer(&errors);

    return 0;
}
