/*
 * shell.c - Quash
 * Authors: Spencer Clark
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>

#define MAX_COMMAND_LINE_LEN 1024
#define MAX_COMMAND_LINE_ARGS 128
#define TIMEOUT_SECONDS 10

char prompt[] = "> ";
char delimiters[] = " \t\r\n";
extern char **environ;


volatile pid_t fg_pid = 0;
void print_prompt() {
  char cwd[MAX_COMMAND_LINE_LEN];
  if (getcwd(cwd, sizeof(cwd)) != NULL)
    printf("%s%s", cwd, prompt);
  else
    printf("%s", prompt);
  fflush(stdout);
}


void sigint_handler(int sig) {
  printf("\n");
  if (fg_pid == 0)

    print_prompt();
  fflush(stdout);
}

void sigalrm_handler(int sig) {
  if (fg_pid > 0)
      kill(fg_pid, SIGKILL);
}

int tokenize(char *line, char **args) {
  int n = 0;
  char *tok = strtok(line, delimiters);
  while (tok !=NULL && n < MAX_COMMAND_LINE_ARGS - 1)
{
        size_t len = strlen(tok);
        if (len >= 2 && (tok[0] == '"' || tok[0] == '\'') && tok[len-1] == tok[0]) {
          tok[len -1] ='\0';
          tok++;
       
        }
        if (tok[0] == '$')
          tok = getenv(tok + 1);

        if (tok != NULL)
          args[n++] = tok;
        tok = strtok(NULL, delimiters);
      }
      args[n] = NULL;
      return n;
}

bool is_builtin(char *cmd) {
  return strcmp(cmd, "cd") == 0 || strcmp(cmd, "pwd") == 0 ||
         strcmp(cmd, "echo") == 0|| strcmp(cmd, "exit") == 0 ||
         strcmp(cmd, "env") == 0 || strcmp(cmd, "setenv") == 0;
  
}
void run_builtin(char **args, int argc) {
  if (strcmp(args[0], "cd") == 0) {
    char *dir = (argc > 1) ? args[1] : getenv("HOME");
    if (dir == NULL || chdir(dir) !=0)
      perror("cd");
  } else if (strcmp(args[0], "pwd") == 0) {
    char cwd[MAX_COMMAND_LINE_LEN];
    if (getcwd(cwd, sizeof(cwd)) != NULL)
      printf("%s\n", cwd);
    else
      perror("pwd");
    } else if (strcmp(args[0], "echo") ==0 ) {
      for (int i = 1; i < argc; i++)
        printf("%s%s", args[i], (i < argc - 1) ? " " : "");
    printf("\n");
  } else if (strcmp(args[0], "exit") == 0) {
    exit(0);
  } else if (strcmp(args[0], "env") == 0) {
    if (argc == 1) {
      for (int i = 0; environ[i] != NULL; i++)
          printf("%s\n", environ[i]);
    } else {
        for (int i = 1; i < argc; i++) {
          char *value = getenv(args[i]);
          if (value != NULL)
              printf("%s\n", value);
        }
    }
  } else if (strcmp(args[0], "setenv") == 0) {
      char *eq = (argc > 1) ? strchr(args[1], '=') : NULL;
      int result = 0;
      if (eq != NULL) {
        *eq = '\0';
        result = setenv(args[1], eq + 1, 1);
      } else if (argc > 2) {
        result = setenv(args[1], args[2], 1);
      
      
      
      } else {
          fprintf(stderr, "usage: setenv name=value\n");

      }
      if (result != 0)
          perror("setenv");
  }
  fflush(stdout);
}


int find_redirects(char **args, int *argc, char **infile, char **outfile) {
  int j = 0;
  *infile = NULL;
  *outfile = NULL;
  for (int i = 0; i < *argc; i++) {
    if (strcmp(args[i], ">") == 0 || strcmp(args[i], "<") == 0) {
      if (i + 1 >= *argc) {
        fprintf(stderr, "missing file name after %s\n", args[i]);
        return -1;
      }
      if (args[i][0] == '>')
          *outfile = args[i + 1];
      else
          *infile = args[i + 1];
      i++;
    } else {
        args[j++] = args[i];
    }
  }
  args[j] = NULL;
  *argc = j;
  return 0;
}

void apply_redirects(char *infile, char *outfile) {
  if (infile != NULL) {
    int fd = open(infile, O_RDONLY);
    if (fd <0) { perror(infile); exit(1); }
    dup2(fd, STDIN_FILENO);
    close(fd);
  }
  if (outfile != NULL) {
    int fd = open(outfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror(outfile); exit(1); }
    dup2(fd, STDOUT_FILENO);
    close(fd);
  }
}
int main() {
    char command_line[MAX_COMMAND_LINE_LEN];
    char cmd_bak[MAX_COMMAND_LINE_LEN];

    char *arguments[MAX_COMMAND_LINE_ARGS];

    signal(SIGINT, sigint_handler);
    signal(SIGALRM, sigalrm_handler);

    while (true) {

        while (waitpid(-1, NULL, WNOHANG) > 0)
          ;

        do {

            print_prompt();

            if ((fgets(command_line, MAX_COMMAND_LINE_LEN, stdin) == NULL) && ferror(stdin)) {
                fprintf(stderr, "fgets error");
                exit(0);

            }

  
    

        } while (command_line[0] == 0x0A);


        if (feof(stdin)) {

          printf("\n");
          fflush(stdout);
         fflush(stderr);
        return 0;
      }

      size_t len = strlen(command_line);
      if (len > 0 && command_line[len - 1] == '\n')
          command_line[len-1] = '\0';
      strcpy(cmd_bak, command_line);


      int argc = tokenize(command_line, arguments);
      if (argc == 0)
          continue;

      bool background = false;
      if (strcmp(arguments[argc - 1], "&")==0) {
          background = true;
          arguments[--argc] = NULL;
          if (argc == 0)
              continue;
      }

      char *infile, *outfile;
      if (find_redirects(arguments, &argc, &infile, &outfile) < 0 || argc == 0)
          continue;




      if (is_builtin(arguments[0]) && infile == NULL && outfile == NULL && !background) {
        run_builtin(arguments, argc);
        continue;

      }

      fflush(stdout);
      pid_t pid = fork();
      if (pid <0) {
          perror("fork");
          continue;

      }

      if (pid == 0) {

        signal(SIGINT, background ? SIG_IGN : SIG_DFL);
        apply_redirects(infile, outfile);
        if (is_builtin(arguments[0])) {
            run_builtin(arguments, argc);
            exit(0);
        }
        execvp(arguments[0], arguments);
        perror("execvp() failed");
        printf("An error occurred.\n");
        exit(1);
      }

      if (background)
          continue;


      fg_pid = pid;
      alarm(TIMEOUT_SECONDS);
      waitpid(pid, NULL, 0);
      alarm(0);
      fg_pid = 0;
        
    }
    return -1;

}