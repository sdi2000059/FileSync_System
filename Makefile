CC = gcc
CFLAGS = -Wall -g -lpthread
TARGETS = fss_manager fss_console worker_process

OBJS_MANAGER = fss_manager.o sync_info_mem_store.o my_inotify.o worker_managment.o commands.o
OBJS_CONSOLE = fss_console.o
OBJS_WORKER = worker_process.o 

all: $(TARGETS)

fss_manager: $(OBJS_MANAGER)
	$(CC) $(CFLAGS) -o fss_manager $(OBJS_MANAGER)

fss_console: $(OBJS_CONSOLE)
	$(CC) $(CFLAGS) -o fss_console $(OBJS_CONSOLE)

worker_process: $(OBJS_WORKER)
	$(CC) $(CFLAGS) -o worker_process $(OBJS_WORKER)

fss_manager.o: fss_manager.c my_inotify.h worker_managment.h commands.h
	$(CC) $(CFLAGS) -c fss_manager.c

commands.o: commands.c commands.h sync_info_mem_store.h worker_managment.h my_inotify.h
	$(CC) $(CFLAGS) -c commands.c

worker_managment.o: worker_managment.c worker_managment.h sync_info_mem_store.h
	$(CC) $(CFLAGS) -c worker_managment.c

fss_console.o: fss_console.c
	$(CC) $(CFLAGS) -c fss_console.c

worker_process.o: worker_process.c worker_managment.h
	$(CC) $(CFLAGS) -c worker_process.c

sync_info_mem_store.o: sync_info_mem_store.c sync_info_mem_store.h
	$(CC) $(CFLAGS) -c sync_info_mem_store.c

my_inotify.o: my_inotify.c sync_info_mem_store.h my_inotify.h
	$(CC) $(CFLAGS) -c my_inotify.c
	
script:	
	chmod +x fss_script.sh

clean:
	rm -f *.o $(TARGETS)