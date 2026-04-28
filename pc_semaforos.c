// Sistemas Distribuidos - Trabalho Pratico 1
// Parte 3: Produtor-Consumidor multithreaded com buffer compartilhado e semaforos.
// Compilar: gcc -O2 -Wall -Wextra -pedantic -std=c11 -pthread pc_semaforos.c -o pc_semaforos
// Exemplo pequeno, imprimindo resultados: ./pc_semaforos 10 2 2 30 --print
// Exemplo de benchmark, sem imprimir cada numero: ./pc_semaforos 100 4 1 100000 --quiet --occ ocupacao.csv

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RANDOM_MAX_VALUE 10000000

typedef struct {
    int buffer_size;
    int producers;
    int consumers;
    long long total_numbers;
    int print_results;
    const char *csv_path;
    const char *occupancy_path;
    uint64_t seed;
} Config;

typedef struct {
    int *buffer;
    int capacity;
    int head;
    int tail;
    int used;

    sem_t empty_slots;
    sem_t full_slots;
    pthread_mutex_t buffer_mutex;
    pthread_mutex_t print_mutex;

    int *occupancy;
    size_t occupancy_len;
    size_t occupancy_cap;

    long long total_numbers;
    int print_results;

    atomic_llong next_ticket;
    atomic_llong produced_real;
    atomic_llong consumed_real;
    atomic_llong prime_count;
} SharedState;

typedef struct {
    SharedState *shared;
    int id;
    uint64_t seed;
} ThreadArg;

static void usage(const char *program_name) {
    fprintf(stderr,
            "Uso: %s <N> <Np> <Nc> [M] [opcoes]\n"
            "\n"
            "Parametros:\n"
            "  N   tamanho do buffer compartilhado\n"
            "  Np  numero de threads produtoras\n"
            "  Nc  numero de threads consumidoras\n"
            "  M   total de numeros a processar; padrao: 100000\n"
            "\n"
            "Opcoes:\n"
            "  --print          imprime cada verificacao de primalidade\n"
            "  --quiet          nao imprime cada numero; recomendado para benchmarks\n"
            "  --csv <arquivo>  acrescenta a linha de resultado em CSV\n"
            "  --occ <arquivo>  salva a ocupacao do buffer ao longo do tempo\n"
            "  --seed <inteiro> define semente base para os geradores aleatorios\n"
            "\n"
            "Exemplo benchmark: %s 100 4 1 100000 --quiet --occ ocupacao.csv\n",
            program_name, program_name);
}

static int parse_ll(const char *text, const char *name, long long *out) {
    char *end = NULL;
    errno = 0;
    long long value = strtoll(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') {
        fprintf(stderr, "Parametro invalido para %s: %s\n", name, text);
        return -1;
    }
    *out = value;
    return 0;
}

static uint64_t default_seed(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_nsec ^ ((uint64_t)ts.tv_sec << 32);
}

static int parse_args(int argc, char **argv, Config *cfg) {
    if (argc < 4) {
        usage(argv[0]);
        return -1;
    }

    memset(cfg, 0, sizeof(*cfg));
    cfg->total_numbers = 100000;
    cfg->print_results = 1;
    cfg->seed = 0;

    long long temp = 0;
    if (parse_ll(argv[1], "N", &temp) != 0) return -1;
    cfg->buffer_size = (int)temp;

    if (parse_ll(argv[2], "Np", &temp) != 0) return -1;
    cfg->producers = (int)temp;

    if (parse_ll(argv[3], "Nc", &temp) != 0) return -1;
    cfg->consumers = (int)temp;

    if (cfg->buffer_size <= 0 || cfg->producers <= 0 || cfg->consumers <= 0) {
        fprintf(stderr, "N, Np e Nc devem ser positivos.\n");
        return -1;
    }

    int m_was_set = 0;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--quiet") == 0) {
            cfg->print_results = 0;
        } else if (strcmp(argv[i], "--print") == 0) {
            cfg->print_results = 1;
        } else if (strcmp(argv[i], "--csv") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--csv precisa de um caminho de arquivo.\n");
                return -1;
            }
            cfg->csv_path = argv[++i];
        } else if (strcmp(argv[i], "--occ") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--occ precisa de um caminho de arquivo.\n");
                return -1;
            }
            cfg->occupancy_path = argv[++i];
        } else if (strcmp(argv[i], "--seed") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--seed precisa de um inteiro.\n");
                return -1;
            }
            long long seed_value = 0;
            if (parse_ll(argv[++i], "seed", &seed_value) != 0) return -1;
            cfg->seed = (uint64_t)seed_value;
        } else if (argv[i][0] != '-') {
            if (m_was_set) {
                fprintf(stderr, "M foi informado mais de uma vez.\n");
                return -1;
            }
            if (parse_ll(argv[i], "M", &cfg->total_numbers) != 0) return -1;
            m_was_set = 1;
        } else {
            fprintf(stderr, "Opcao desconhecida: %s\n", argv[i]);
            return -1;
        }
    }

    if (cfg->total_numbers < 0) {
        fprintf(stderr, "M deve ser maior ou igual a zero.\n");
        return -1;
    }
    if (cfg->seed == 0) {
        cfg->seed = default_seed();
    }

    return 0;
}

static int checked_sem_wait(sem_t *sem) {
    while (sem_wait(sem) != 0) {
        if (errno == EINTR) {
            continue;
        }
        perror("sem_wait");
        return -1;
    }
    return 0;
}

static int checked_sem_post(sem_t *sem) {
    if (sem_post(sem) != 0) {
        perror("sem_post");
        return -1;
    }
    return 0;
}

static int is_prime(int n) {
    if (n < 2) return 0;
    if (n == 2) return 1;
    if (n % 2 == 0) return 0;

    for (int d = 3; d <= n / d; d += 2) {
        if (n % d == 0) return 0;
    }
    return 1;
}

static uint64_t xorshift64(uint64_t *state) {
    uint64_t x = *state;
    if (x == 0) {
        x = 0x9e3779b97f4a7c15ULL;
    }
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *state = x;
    return x;
}

static int push_item(SharedState *shared, int value) {
    if (checked_sem_wait(&shared->empty_slots) != 0) return -1;

    pthread_mutex_lock(&shared->buffer_mutex);
    shared->buffer[shared->tail] = value;
    shared->tail = (shared->tail + 1) % shared->capacity;
    shared->used++;
    if (shared->occupancy_len < shared->occupancy_cap) {
        shared->occupancy[shared->occupancy_len++] = shared->used;
    }
    pthread_mutex_unlock(&shared->buffer_mutex);

    if (checked_sem_post(&shared->full_slots) != 0) return -1;
    return 0;
}

static int pop_item(SharedState *shared, int *value) {
    if (checked_sem_wait(&shared->full_slots) != 0) return -1;

    pthread_mutex_lock(&shared->buffer_mutex);
    *value = shared->buffer[shared->head];
    shared->head = (shared->head + 1) % shared->capacity;
    shared->used--;
    if (shared->occupancy_len < shared->occupancy_cap) {
        shared->occupancy[shared->occupancy_len++] = shared->used;
    }
    pthread_mutex_unlock(&shared->buffer_mutex);

    if (checked_sem_post(&shared->empty_slots) != 0) return -1;
    return 0;
}

static void *producer_thread(void *arg_ptr) {
    ThreadArg *arg = (ThreadArg *)arg_ptr;
    SharedState *shared = arg->shared;
    uint64_t rng_state = arg->seed + 0x9e3779b97f4a7c15ULL * (uint64_t)(arg->id + 1);

    for (;;) {
        long long ticket = atomic_fetch_add_explicit(&shared->next_ticket, 1, memory_order_relaxed);
        if (ticket >= shared->total_numbers) {
            break;
        }

        int value = (int)(xorshift64(&rng_state) % RANDOM_MAX_VALUE) + 1;
        if (push_item(shared, value) != 0) {
            break;
        }
        atomic_fetch_add_explicit(&shared->produced_real, 1, memory_order_relaxed);
    }

    return NULL;
}

static void *consumer_thread(void *arg_ptr) {
    ThreadArg *arg = (ThreadArg *)arg_ptr;
    SharedState *shared = arg->shared;

    for (;;) {
        int value = 0;
        if (pop_item(shared, &value) != 0) {
            break;
        }
        if (value == 0) {
            break;
        }

        int prime = is_prime(value);
        if (prime) {
            atomic_fetch_add_explicit(&shared->prime_count, 1, memory_order_relaxed);
        }

        long long consumed_index = atomic_fetch_add_explicit(&shared->consumed_real, 1, memory_order_relaxed) + 1;

        if (shared->print_results) {
            pthread_mutex_lock(&shared->print_mutex);
            printf("Consumidor %d: %d -> %s (processado %lld)\n",
                   arg->id, value, prime ? "primo" : "nao primo", consumed_index);
            pthread_mutex_unlock(&shared->print_mutex);
        }
    }

    return NULL;
}

static double seconds_between(struct timespec start, struct timespec end) {
    double s = (double)(end.tv_sec - start.tv_sec);
    double ns = (double)(end.tv_nsec - start.tv_nsec) / 1000000000.0;
    return s + ns;
}

static int write_occupancy_csv(const char *path, const SharedState *shared) {
    if (path == NULL || path[0] == '\0') {
        return 0;
    }

    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror("fopen ocupacao");
        return -1;
    }

    fprintf(f, "operacao,ocupacao\n");
    for (size_t i = 0; i < shared->occupancy_len; i++) {
        fprintf(f, "%zu,%d\n", i + 1, shared->occupancy[i]);
    }

    fclose(f);
    return 0;
}

static int file_exists(const char *path) {
    FILE *f = fopen(path, "r");
    if (f == NULL) return 0;
    fclose(f);
    return 1;
}

static int append_result_csv(const Config *cfg, double seconds,
                             long long produced, long long consumed, long long primes) {
    if (cfg->csv_path == NULL || cfg->csv_path[0] == '\0') {
        return 0;
    }

    int exists = file_exists(cfg->csv_path);
    FILE *f = fopen(cfg->csv_path, "a");
    if (f == NULL) {
        perror("fopen csv");
        return -1;
    }

    if (!exists) {
        fprintf(f, "N,Np,Nc,M,seconds,produced,consumed,primes\n");
    }
    fprintf(f, "%d,%d,%d,%lld,%.9f,%lld,%lld,%lld\n",
            cfg->buffer_size, cfg->producers, cfg->consumers, cfg->total_numbers,
            seconds, produced, consumed, primes);

    fclose(f);
    return 0;
}

static int init_shared(const Config *cfg, SharedState *shared) {
    memset(shared, 0, sizeof(*shared));
    shared->capacity = cfg->buffer_size;
    shared->total_numbers = cfg->total_numbers;
    shared->print_results = cfg->print_results;

    shared->buffer = (int *)calloc((size_t)cfg->buffer_size, sizeof(int));
    if (shared->buffer == NULL) {
        perror("calloc buffer");
        return -1;
    }

    shared->occupancy_cap = (size_t)(2 * cfg->total_numbers + 2 * cfg->consumers + 16);
    if (shared->occupancy_cap < 16) {
        shared->occupancy_cap = 16;
    }
    shared->occupancy = (int *)malloc(shared->occupancy_cap * sizeof(int));
    if (shared->occupancy == NULL) {
        perror("malloc occupancy");
        free(shared->buffer);
        return -1;
    }

    if (pthread_mutex_init(&shared->buffer_mutex, NULL) != 0) {
        perror("pthread_mutex_init buffer");
        free(shared->occupancy);
        free(shared->buffer);
        return -1;
    }
    if (pthread_mutex_init(&shared->print_mutex, NULL) != 0) {
        perror("pthread_mutex_init print");
        pthread_mutex_destroy(&shared->buffer_mutex);
        free(shared->occupancy);
        free(shared->buffer);
        return -1;
    }

    if (sem_init(&shared->empty_slots, 0, (unsigned int)cfg->buffer_size) != 0) {
        perror("sem_init empty_slots");
        pthread_mutex_destroy(&shared->print_mutex);
        pthread_mutex_destroy(&shared->buffer_mutex);
        free(shared->occupancy);
        free(shared->buffer);
        return -1;
    }
    if (sem_init(&shared->full_slots, 0, 0) != 0) {
        perror("sem_init full_slots");
        sem_destroy(&shared->empty_slots);
        pthread_mutex_destroy(&shared->print_mutex);
        pthread_mutex_destroy(&shared->buffer_mutex);
        free(shared->occupancy);
        free(shared->buffer);
        return -1;
    }

    atomic_init(&shared->next_ticket, 0);
    atomic_init(&shared->produced_real, 0);
    atomic_init(&shared->consumed_real, 0);
    atomic_init(&shared->prime_count, 0);

    return 0;
}

static void destroy_shared(SharedState *shared) {
    sem_destroy(&shared->empty_slots);
    sem_destroy(&shared->full_slots);
    pthread_mutex_destroy(&shared->print_mutex);
    pthread_mutex_destroy(&shared->buffer_mutex);
    free(shared->occupancy);
    free(shared->buffer);
}

int main(int argc, char **argv) {
    Config cfg;
    if (parse_args(argc, argv, &cfg) != 0) {
        return EXIT_FAILURE;
    }

    SharedState shared;
    if (init_shared(&cfg, &shared) != 0) {
        return EXIT_FAILURE;
    }

    pthread_t *producer_threads = (pthread_t *)calloc((size_t)cfg.producers, sizeof(pthread_t));
    pthread_t *consumer_threads = (pthread_t *)calloc((size_t)cfg.consumers, sizeof(pthread_t));
    ThreadArg *producer_args = (ThreadArg *)calloc((size_t)cfg.producers, sizeof(ThreadArg));
    ThreadArg *consumer_args = (ThreadArg *)calloc((size_t)cfg.consumers, sizeof(ThreadArg));

    if (producer_threads == NULL || consumer_threads == NULL || producer_args == NULL || consumer_args == NULL) {
        perror("calloc threads");
        free(producer_threads);
        free(consumer_threads);
        free(producer_args);
        free(consumer_args);
        destroy_shared(&shared);
        return EXIT_FAILURE;
    }

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    for (int i = 0; i < cfg.consumers; i++) {
        consumer_args[i].shared = &shared;
        consumer_args[i].id = i + 1;
        consumer_args[i].seed = cfg.seed;
        if (pthread_create(&consumer_threads[i], NULL, consumer_thread, &consumer_args[i]) != 0) {
            perror("pthread_create consumidor");
            destroy_shared(&shared);
            return EXIT_FAILURE;
        }
    }

    for (int i = 0; i < cfg.producers; i++) {
        producer_args[i].shared = &shared;
        producer_args[i].id = i + 1;
        producer_args[i].seed = cfg.seed;
        if (pthread_create(&producer_threads[i], NULL, producer_thread, &producer_args[i]) != 0) {
            perror("pthread_create produtor");
            destroy_shared(&shared);
            return EXIT_FAILURE;
        }
    }

    for (int i = 0; i < cfg.producers; i++) {
        pthread_join(producer_threads[i], NULL);
    }

    // Uma sentinela por consumidor encerra as threads consumidoras sem deadlock.
    // Como as sentinelas sao inseridas apos o fim dos produtores, o FIFO garante
    // que todos os itens reais venham antes delas.
    for (int i = 0; i < cfg.consumers; i++) {
        if (push_item(&shared, 0) != 0) {
            destroy_shared(&shared);
            return EXIT_FAILURE;
        }
    }

    for (int i = 0; i < cfg.consumers; i++) {
        pthread_join(consumer_threads[i], NULL);
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    double seconds = seconds_between(start, end);

    long long produced = atomic_load_explicit(&shared.produced_real, memory_order_relaxed);
    long long consumed = atomic_load_explicit(&shared.consumed_real, memory_order_relaxed);
    long long primes = atomic_load_explicit(&shared.prime_count, memory_order_relaxed);

    int ok = 1;
    if (write_occupancy_csv(cfg.occupancy_path, &shared) != 0) ok = 0;
    if (append_result_csv(&cfg, seconds, produced, consumed, primes) != 0) ok = 0;

    printf("RESULT,%d,%d,%d,%lld,%.9f,%lld,%lld,%lld\n",
           cfg.buffer_size, cfg.producers, cfg.consumers, cfg.total_numbers,
           seconds, produced, consumed, primes);

    if (produced != cfg.total_numbers || consumed != cfg.total_numbers) {
        fprintf(stderr, "Aviso: produzido=%lld, consumido=%lld, esperado=%lld\n",
                produced, consumed, cfg.total_numbers);
        ok = 0;
    }

    free(producer_threads);
    free(consumer_threads);
    free(producer_args);
    free(consumer_args);
    destroy_shared(&shared);

    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
