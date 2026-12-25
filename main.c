#define _GNU_SOURCE

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char *prog_name;
static unsigned int wait_second = 0;
static const char *wait_path = nullptr;

[[noreturn]] static void exit_error(int line, const char *msg) {
  fprintf(stderr, "[ERROR %s] line %d: %s\n", prog_name, line, msg);
  _exit(1);
}

[[noreturn]] static void exit_errno(int line) {
  exit_error(line, strerror(errno));
}

[[noreturn]] static void exec_child_or_exit_error(int line, char *argv[]) {
  execvp(argv[0], argv);
  exit_errno(line);
}

[[noreturn]] static void main_pause();
[[noreturn]] static void main_with_child(char *argv[]);

int main(int argc, char *argv[]) {
  prog_name = argv[0];

  char *wait_second_env = getenv("PID1_WAIT_SECOND");
  if (wait_second_env) {
    int i = atoi(wait_second_env);
    if (i > 0) wait_second = (unsigned int)i;
  }
  if (wait_second == 0) wait_second = 5;
  if (asprintf(&wait_second_env, "%u", wait_second) < 0) exit_errno(__LINE__);
  setenv("PID1_WAIT_SECOND", wait_second_env, true);
  free(wait_second_env);

  wait_path = getenv("PID1_WAIT_PATH");
  if (!wait_path) wait_path = "/run/pid1.wait";
  setenv("PID1_WAIT_PATH", wait_path, true);

  for (int i = 1; i < argc; i++) {
    if (strcmp("--", argv[i]) == 0) {
      argc -= i;
      argv += i;
      break;
    }
  }
  argc--;
  argv++;

  if (argc == 0) main_pause();
  else main_with_child(argv);

  exit_error(__LINE__, "DEAD CODE !!");
}

static bool kill_all_and_wait_till_complete() {
  if (getpid() != 1) exit_error(__LINE__, "expecting this function to be called when pid == 1");

  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGCHLD);
  sigaddset(&mask, SIGALRM);
  if (sigprocmask(SIG_BLOCK, &mask, nullptr) < 0) exit_errno(__LINE__);

  kill(-1, SIGCONT);
  kill(-1, SIGTERM);
  alarm(wait_second);

  bool completed = false;
  while (true) {
    pid_t wpid;
    while ((wpid = waitpid(-1, nullptr, WNOHANG)) > 0);
    if (wpid == -1 && errno == ECHILD) {
      completed = true;
      break;
    }
    if (sigwaitinfo(&mask, nullptr) == SIGCHLD) continue;
    if (unlink(wait_path) != 0) break;
    alarm(wait_second);
  }

  kill(-1, SIGKILL);

  alarm(0);
  sigset_t alarm_only;
  sigemptyset(&alarm_only);
  sigaddset(&alarm_only, SIGALRM);
  sigtimedwait(&alarm_only, nullptr, &(struct timespec){});

  if (sigprocmask(SIG_UNBLOCK, &mask, nullptr) < 0) exit_errno(__LINE__);
  return completed;
}

[[noreturn]] static void main_pause() {
  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGCHLD);
  sigaddset(&mask, SIGTERM);
  sigaddset(&mask, SIGINT);
  if (sigprocmask(SIG_BLOCK, &mask, nullptr) < 0) exit_errno(__LINE__);

  while (true) {
    while (waitpid(-1, nullptr, WNOHANG) > 0);
    if (sigwaitinfo(&mask, nullptr) != SIGCHLD) break;
  }

  if (sigprocmask(SIG_UNBLOCK, &mask, nullptr) < 0) exit_errno(__LINE__);

  if (getpid() == 1) _exit(kill_all_and_wait_till_complete() ? EXIT_SUCCESS : EXIT_FAILURE);
  else _exit(EXIT_SUCCESS);
}

[[noreturn]] static void main_with_child(char *argv[]) {
  if (getpid() != 1) {
    fprintf(stderr, "[WARNING]: %s will not working unless running as pid 1, will exec directly\n", prog_name);
    exec_child_or_exit_error(__LINE__, argv);
    exit_error(__LINE__, "DEAD CODE !!");
  }

  for (int fd = 0; fd < 3; fd++) ioctl(fd, TIOCNOTTY);

  pid_t cpid = fork();
  if (cpid == -1) exit_errno(__LINE__);
  else if (cpid == 0) {
    setsid();
    for (int fd = 0; fd < 3; fd++) ioctl(fd, TIOCSCTTY, 1);
    exec_child_or_exit_error(__LINE__, argv);
    exit_error(__LINE__, "DEAD CODE !!");
  }

  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGCHLD);
  sigaddset(&mask, SIGHUP);
  sigaddset(&mask, SIGINT);
  sigaddset(&mask, SIGQUIT);
  sigaddset(&mask, SIGTERM);
  sigaddset(&mask, SIGUSR1);
  sigaddset(&mask, SIGUSR2);
  sigaddset(&mask, SIGWINCH);
  if (sigprocmask(SIG_BLOCK, &mask, nullptr) < 0) exit_errno(__LINE__);

  int cstatus;
  while (true) {
    pid_t wpid = waitpid(-1, &cstatus, WNOHANG);
    if (wpid == cpid && (WIFEXITED(cstatus) || WIFSIGNALED(cstatus))) break;
    if (wpid > 0) continue;
    int sig = sigwaitinfo(&mask, nullptr);
    if (sig == SIGCHLD) continue;
    kill(cpid, sig);
  }

  if (sigprocmask(SIG_UNBLOCK, &mask, nullptr) < 0) exit_errno(__LINE__);

  kill_all_and_wait_till_complete();

  if (WIFEXITED(cstatus)) _exit(WEXITSTATUS(cstatus));
  else kill(getpid(), WTERMSIG(cstatus));

  _exit(128 + WTERMSIG(cstatus));
}
