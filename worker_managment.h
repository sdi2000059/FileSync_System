#include <sys/types.h>           
#include "sync_info_mem_store.h" 

#define PATH_MAX 4096

extern int active_workers;          
extern int worker_limit;            
extern int inotify_fd;              
extern FILE* manager_logfile;  

typedef struct WorkerInfo {
    pid_t pid;
    char source_dir[PATH_MAX];
    struct WorkerInfo* next;
} WorkerInfo;

extern WorkerInfo* worker_list_head;

typedef struct Syncing {
    char source[PATH_MAX];
    char target[PATH_MAX];
    char filename[PATH_MAX];
    char operation[10];
    struct SyncTask* next;
} Syncing;

extern Syncing* queue_head;
extern Syncing* queue_tail;

void add_infos(pid_t pid, const char* source_dir);
void rm_infos(pid_t pid);
void extra_worker(const char* src, const char* tgt, const char* file, const char* op);
struct Syncing* minus_worker();
int start_worker(const char* source_dir, const char* target_dir, const char* filename, const char* operation);
void check_workers();