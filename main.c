#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "joblist.h"
#include "try.h"
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include "try.h"
#include <readline/readline.h>
#include <readline/history.h>

#define PROMPT "$ "

int last_statut = 0;

// static char *readCmdLine(void) {
//   fprintf(stderr, "%s", PROMPT);
//   char *result = NULL;
//   size_t len = 0;
//   if (getline(&result, &len, stdin) == -1) {
//     fprintf(stderr, "\n");
//     free(result);
//     result = NULL;
//   }
//   else {
//     len = strlen(result);
//     if (len > 0 && result[len - 1] == '\n') {
//       result[len - 1] = '\0';
//     }
//   }
//   return result;
// }

static char *readCmdLine(void) {
  char *line = readline("$ ");
  if(!line) {
    perror("readline");
  }
  if(*line) {
    add_history(line);
  }

  return line;
}

int builtinCD(int argc, char** argv){
  if(argc == 1){
    char *home = getenv("HOME");
    return chdir(home);
  }
  return chdir(argv[1]);
}

int builtExit(int argc, char** argv){
  int last_value = last_statut;
  if(argc >= 2){
    last_value = atoi(argv[1]);
  }
  exit(last_value);
  return last_value;
}

void redirection(Proc* proc){
  int fd_out;
  int fd_in;
  if(proc->redin){
    fd_in = open(proc->redin, O_RDONLY);
    dup2(fd_in, STDIN_FILENO);
    close(fd_in);
  }else if(proc->redout){
    if(!proc->append){
      fd_out = open(proc->redout, O_CREAT | O_WRONLY | O_APPEND, 0644);
    }else{
      fd_out = open(proc->redout, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    }
    dup2(fd_out, STDOUT_FILENO); 
    close(fd_out);
  }

}

void pipeline(Job *job){
  int p[2];
  pid_t pid;
  int nb_pipe = 0;
  int tmp;
  Proc* courant = job->pipeline->head;
  while(courant){
    nb_pipe++;
    courant = courant->next;
  }
  int cpt = 0;
  for(Proc* proc = job->pipeline->head; proc && cpt < nb_pipe; proc = proc->next, cpt++){
    int isFirst = (cpt == 0);
    int isLast = (cpt == nb_pipe - 1);
    if(!isLast){
      pipe(p);
    }
    switch(pid = fork()){
      case 0:
        if(!isFirst){
          try(dup2(tmp, STDIN_FILENO));
          close(tmp);
        }
        if(!isLast){
          try(dup2(p[1], STDOUT_FILENO));
          close(p[1]);
          close(p[0]);
        }
        redirection(proc);
        try(execvp(proc->args->array[0], proc->args->array));
        break;
      default:
        if(!isFirst){
          close(tmp);
        }
        if(!isLast){
          close(p[1]);
          tmp = p[0];
        }
        break;
    }
  }

  if(!job->bg){
    int status;
    while(wait(&status) > 0){
      if(WIFEXITED(status)){
        last_statut = WEXITSTATUS(status);
      }
      else if(WIFSIGNALED(status)){
        last_statut = 128 + WTERMSIG(status);
      }
    }
  }
}

void commande_simple(Job* job){
  int wstatut;
  pid_t pid;
  if(strcmp(job->pipeline->head->args->array[0], "cd") == 0){
    builtinCD(job->pipeline->head->args->size, job->pipeline->head->args->array);
  }
  if(strcmp(job->pipeline->head->args->array[0], "exit") == 0){
    builtExit(job->pipeline->head->args->size, job->pipeline->head->args->array);
  }
  if(job->pipeline->head->next == NULL){
    switch(pid = fork()){
      case 0:
        redirection(job->pipeline->head);
        execvp(job->pipeline->head->args->array[0], job->pipeline->head->args->array);
        break;
      default:
        if(!job->bg){
          if(waitpid(pid, &wstatut, 0) == -1){
            perror("waitpid");
          }
        }
        if(WIFEXITED(wstatut)){
          last_statut = WEXITSTATUS(wstatut);
        }
        else if(WIFSIGNALED(wstatut)){
          last_statut = 128 + WTERMSIG(wstatut);
        }
        break;
    }
  }else{
    pipeline(job);
  }
}

int main(void) {
  while (true) {
    char *line = readCmdLine();
    if (!line) {
      break;
    }
    Job *job = newJobFromCmdLine(line);
    if (job){
      // TODO: Do something more useful with the job!
      commande_simple(job);
      // printJob(job);
      delJob(job);
    }
  }
  exit(EXIT_SUCCESS);
}
