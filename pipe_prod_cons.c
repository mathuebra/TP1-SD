// Sistemas Distribuidos - Trabalho Pratico 1
// Parte 2: Produtor-Consumidor usando anonymous pipe + fork().
// Compilar: gcc -O2 -Wall -Wextra -pedantic -std=c11 pipe_prod_cons.c -o pipe_prod_cons
// Executar: ./pipe_prod_cons 20

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

// A especificacao sugere mensagens de tamanho fixo. Aqui sao 20 bytes:
// 19 caracteres decimais com zero a esquerda + '\0'.
#define MSG_SIZE 20

static int write_all(int fd, const void *buffer, size_t count) {
    const char *ptr = (const char *)buffer;
    size_t written = 0;

    while (written < count) {
        ssize_t ret = write(fd, ptr + written, count - written);
        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (ret == 0) {
            return -1;
        }
        written += (size_t)ret;
    }

    return 0;
}

static int read_all(int fd, void *buffer, size_t count) {
    char *ptr = (char *)buffer;
    size_t received = 0;

    while (received < count) {
        ssize_t ret = read(fd, ptr + received, count - received);
        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (ret == 0) {
            // EOF antes de completar a mensagem.
            return 1;
        }
        received += (size_t)ret;
    }

    return 0;
}

static int send_number(int fd, uint64_t value) {
    char msg[MSG_SIZE];

    // 19 digitos cabem no buffer junto com o terminador '\0'.
    // Para os valores gerados neste trabalho isso e mais que suficiente.
    int ret = snprintf(msg, sizeof(msg), "%019" PRIu64, value);
    if (ret < 0 || ret >= MSG_SIZE) {
        fprintf(stderr, "Erro: numero grande demais para a mensagem fixa: %" PRIu64 "\n", value);
        return -1;
    }

    return write_all(fd, msg, MSG_SIZE);
}

static int receive_number(int fd, uint64_t *value) {
    char msg[MSG_SIZE];
    int ret = read_all(fd, msg, MSG_SIZE);

    if (ret != 0) {
        return ret;
    }

    msg[MSG_SIZE - 1] = '\0';
    errno = 0;
    char *end = NULL;
    unsigned long long parsed = strtoull(msg, &end, 10);
    if (errno != 0 || end == msg) {
        return -1;
    }

    *value = (uint64_t)parsed;
    return 0;
}

static int is_prime_u64(uint64_t n) {
    if (n < 2) {
        return 0;
    }
    if (n == 2) {
        return 1;
    }
    if (n % 2 == 0) {
        return 0;
    }

    for (uint64_t d = 3; d <= n / d; d += 2) {
        if (n % d == 0) {
            return 0;
        }
    }
    return 1;
}

static void producer(int write_fd, unsigned long long amount) {
    srand((unsigned int)(time(NULL) ^ (unsigned int)getpid()));

    uint64_t current = 1;
    for (unsigned long long i = 0; i < amount; i++) {
        if (send_number(write_fd, current) != 0) {
            perror("produtor: write no pipe");
            close(write_fd);
            exit(EXIT_FAILURE);
        }

        uint64_t delta = (uint64_t)(rand() % 100 + 1);
        current += delta;
    }

    // Sentinela de fim, conforme especificacao.
    if (send_number(write_fd, 0) != 0) {
        perror("produtor: write sentinela");
        close(write_fd);
        exit(EXIT_FAILURE);
    }

    close(write_fd);
}

static void consumer(int read_fd) {
    for (;;) {
        uint64_t value = 0;
        int ret = receive_number(read_fd, &value);

        if (ret == 1) {
            fprintf(stderr, "consumidor: EOF inesperado no pipe\n");
            close(read_fd);
            exit(EXIT_FAILURE);
        }
        if (ret != 0) {
            perror("consumidor: read/parse do pipe");
            close(read_fd);
            exit(EXIT_FAILURE);
        }

        if (value == 0) {
            break;
        }

        printf("Consumidor: %" PRIu64 " -> %s\n", value,
               is_prime_u64(value) ? "primo" : "nao primo");
        fflush(stdout);
    }

    close(read_fd);
}

static void usage(const char *program_name) {
    fprintf(stderr, "Uso: %s <quantidade_de_numeros>\n", program_name);
    fprintf(stderr, "Exemplo: %s 1000\n", program_name);
}

int main(int argc, char **argv) {
    if (argc != 2) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    errno = 0;
    char *end = NULL;
    unsigned long long amount = strtoull(argv[1], &end, 10);
    if (errno != 0 || end == argv[1] || *end != '\0') {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    int pipe_fd[2];
    if (pipe(pipe_fd) != 0) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(pipe_fd[0]);
        close(pipe_fd[1]);
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        // Filho: consumidor. Fecha a ponta de escrita.
        close(pipe_fd[1]);
        consumer(pipe_fd[0]);
        return EXIT_SUCCESS;
    }

    // Pai: produtor. Fecha a ponta de leitura.
    close(pipe_fd[0]);
    producer(pipe_fd[1], amount);

    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "O processo consumidor terminou com erro.\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
