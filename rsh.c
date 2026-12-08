#include <stdio.h>
#include <stdlib.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>

#define N 13

extern char **environ;

char uName[20];

char *allowed[N] = {"cp","touch","mkdir","ls","pwd","cat","grep","chmod","diff","cd","exit","help","sendmsg"};

struct message {
    char source[50];
    char target[50];
    char msg[200];
};

void terminate(int sig) {
    printf("Exiting....\n");
    fflush(stdout);
    exit(0);
}

void sendmsg (char *user, char *target, char *msg) {
    struct message req;
    memset(&req, 0, sizeof(req));
    strncpy(req.source, user, sizeof(req.source) - 1);
    strncpy(req.target, target, sizeof(req.target) - 1);
    strncpy(req.msg, msg, sizeof(req.msg) - 1);

    int fd = open("serverFIFO", O_WRONLY);
    if (fd < 0) {
        perror("open serverFIFO");
        return;
    }
    write(fd, &req, sizeof(req));
    close(fd);
}

void* messageListener(void *arg) {
    struct message req;
    int fd = open(uName, O_RDONLY);
    int dummyfd = open(uName, O_WRONLY);   // keeps the FIFO open so read() blocks instead of returning EOF
    (void)dummyfd;

    while (1) {
        ssize_t n = read(fd, &req, sizeof(req));
        if (n != (ssize_t)sizeof(req)) continue;
        printf("Incoming message from %s: %s\n", req.source, req.msg);
        fflush(stdout);
    }
    pthread_exit((void*)0);
}

int isAllowed(const char*cmd) {
    int i;
    for (i=0;i<N;i++) {
        if (strcmp(cmd,allowed[i])==0) {
            return 1;
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    pid_t pid;
    char **cargv;
    char *path;
    char line[256];
    int status;
    posix_spawnattr_t attr;

    if (argc!=2) {
        printf("Usage: ./rsh <username>\n");
        exit(1);
    }
    signal(SIGINT,terminate);

    strcpy(uName,argv[1]);

    // create the message listener thread
    pthread_t listener;
    pthread_create(&listener, NULL, messageListener, NULL);

    while (1) {
        fprintf(stderr,"rsh>");

        if (fgets(line,256,stdin)==NULL) { usleep(10000); continue; }

        if (strcmp(line,"\n")==0) continue;

        line[strcspn(line,"\r\n")]='\0';
        if (line[0]=='\0') continue;

        char cmd[256];
        char line2[256];
        strcpy(line2,line);

        char *first = strtok(line," ");
        if (first == NULL) continue;
        strcpy(cmd,first);

        if (!isAllowed(cmd)) {
            printf("NOT ALLOWED!\n");
            fflush(stdout);
            continue;
        }

        if (strcmp(cmd,"sendmsg")==0) {
            char *target = strtok(NULL," ");
            if (target == NULL) {
                printf("sendmsg: you have to specify target user\n");
                fflush(stdout);
                continue;
            }
            char *msg = strtok(NULL,"");     // rest of the line, spaces included
            while (msg != NULL && *msg == ' ') msg++;
            if (msg == NULL || *msg == '\0') {
                printf("sendmsg: you have to enter a message\n");
                fflush(stdout);
                continue;
            }
            sendmsg(uName, target, msg);
            continue;
        }

        if (strcmp(cmd,"exit")==0) break;

        if (strcmp(cmd,"cd")==0) {
            char *targetDir=strtok(NULL," ");
            if (strtok(NULL," ")!=NULL) {
                printf("-rsh: cd: too many arguments\n");
                fflush(stdout);
            }
            else if (targetDir != NULL) {
                chdir(targetDir);
            }
            continue;
        }

        if (strcmp(cmd,"help")==0) {
            printf("The allowed commands are:\n");
            for (int i=0;i<N;i++) {
                printf("%d: %s\n",i+1,allowed[i]);
            }
            fflush(stdout);
            continue;
        }

        cargv = (char**)malloc(sizeof(char*));
        cargv[0] = (char *)malloc(strlen(cmd)+1);
        path = (char *)malloc(9+strlen(cmd)+1);
        strcpy(path,cmd);
        strcpy(cargv[0],cmd);

        char *attrToken = strtok(line2," "); /* skip cargv[0] which is completed already */
        attrToken = strtok(NULL, " ");
        int n = 1;
        while (attrToken!=NULL) {
            n++;
            cargv = (char**)realloc(cargv,sizeof(char*)*n);
            cargv[n-1] = (char *)malloc(strlen(attrToken)+1);
            strcpy(cargv[n-1],attrToken);
            attrToken = strtok(NULL, " ");
        }
        cargv = (char**)realloc(cargv,sizeof(char*)*(n+1));
        cargv[n] = NULL;

        posix_spawnattr_init(&attr);

        fflush(stdout);
        if (posix_spawnp(&pid, path, NULL, &attr, cargv, environ) != 0) {
            perror("spawn failed");
            exit(EXIT_FAILURE);
        }

        if (waitpid(pid, &status, 0) == -1) {
            perror("waitpid failed");
            exit(EXIT_FAILURE);
        }

        posix_spawnattr_destroy(&attr);
    }
    return 0;
}