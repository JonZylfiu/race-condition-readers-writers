#include <fcntl.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define BALANCA_FILLESTARE 100000L
#define SHUMA_TOTALE       (2 * BALANCA_FILLESTARE)
#define N_PARAZGJEDHUR     20000
#define NUMRI_LEXUESVE     2

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "_Atomic int duhet te jete lock-free");

typedef struct {
    volatile long llogaria_A;
    volatile long llogaria_B;

    int numri_lexuesve_aktive;

    _Atomic int shkruesit_perfunduan;

    long lexime_gjithsej[NUMRI_LEXUESVE];
    long lexime_jokonsistente[NUMRI_LEXUESVE];
} Banka;

static sem_t *mutex;
static sem_t *rw_mutex;

static int me_sinkronizim = 0;

static void vonese(void) {
    for (volatile int i = 0; i < 300; i++) { }
}

static void shkruesi_hyn(void) {
    if (me_sinkronizim) sem_wait(rw_mutex);
}

static void shkruesi_del(void) {
    if (me_sinkronizim) sem_post(rw_mutex);
}

static void lexuesi_hyn(Banka *b) {
    if (!me_sinkronizim) return;
    sem_wait(mutex);
    b->numri_lexuesve_aktive++;
    if (b->numri_lexuesve_aktive == 1)
        sem_wait(rw_mutex);
    sem_post(mutex);
}

static void lexuesi_del(Banka *b) {
    if (!me_sinkronizim) return;
    sem_wait(mutex);
    b->numri_lexuesve_aktive--;
    if (b->numri_lexuesve_aktive == 0)
        sem_post(rw_mutex);
    sem_post(mutex);
}

static void procesi_shkrues(Banka *b, int id, int nga_A_ne_B, int n) {
    for (int i = 0; i < n; i++) {
        shkruesi_hyn();

        long a = b->llogaria_A;
        long bb = b->llogaria_B;
        vonese();
        if (nga_A_ne_B) {
            b->llogaria_A = a - 1;
            vonese();
            b->llogaria_B = bb + 1;
        } else {
            b->llogaria_B = bb - 1;
            vonese();
            b->llogaria_A = a + 1;
        }

        shkruesi_del();
    }
    printf("  [P%d] (pid %d) perfundoi %d transfere %s\n",
           id, getpid(), n, nga_A_ne_B ? "A -> B" : "B -> A");
    fflush(stdout);
}

static void procesi_lexues(Banka *b, int id) {
    long gjithsej = 0, gabim = 0;
    while (!atomic_load(&b->shkruesit_perfunduan)) {
        lexuesi_hyn(b);
        long a = b->llogaria_A;
        vonese();
        long bb = b->llogaria_B;
        lexuesi_del(b);

        gjithsej++;
        if (a + bb != SHUMA_TOTALE) gabim++;
        usleep(50);
    }
    b->lexime_gjithsej[id] = gjithsej;
    b->lexime_jokonsistente[id] = gabim;
}

static int prit(pid_t pid) {
    int status;
    if (waitpid(pid, &status, 0) < 0) { perror("waitpid"); return 0; }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int ekzekuto(int sinkronizim, int n) {
    me_sinkronizim = sinkronizim;

    Banka *b = mmap(NULL, sizeof(Banka), PROT_READ | PROT_WRITE,
                    MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (b == MAP_FAILED) { perror("mmap"); exit(1); }
    memset((void *)b, 0, sizeof(Banka));
    atomic_init(&b->shkruesit_perfunduan, 0);
    b->llogaria_A = BALANCA_FILLESTARE;
    b->llogaria_B = BALANCA_FILLESTARE;

    char emri1[64], emri2[64];
    snprintf(emri1, sizeof emri1, "/rw_mutex_%d", getpid());
    snprintf(emri2, sizeof emri2, "/mutex_%d", getpid());
    sem_unlink(emri1);
    sem_unlink(emri2);
    rw_mutex = sem_open(emri1, O_CREAT | O_EXCL, 0600, 1);
    mutex    = sem_open(emri2, O_CREAT | O_EXCL, 0600, 1);
    if (rw_mutex == SEM_FAILED || mutex == SEM_FAILED) {
        perror("sem_open"); exit(1);
    }

    sem_unlink(emri1);
    sem_unlink(emri2);

    printf("\n==============================================================\n");
    printf(" %s\n", sinkronizim
           ? "ME SINKRONIZIM - zgjidhja Lexues-Shkrues (semafore)"
           : "PA SINKRONIZIM - demonstrimi i RACE CONDITION");
    printf("==============================================================\n");
    printf("  Gjendja fillestare: A = %ld, B = %ld, A+B = %ld\n",
           b->llogaria_A, b->llogaria_B, b->llogaria_A + b->llogaria_B);
    printf("  P1 ben %d transfere A->B, P2 ben %d transfere B->A\n\n", n, n);
    fflush(stdout);

    pid_t lexuesit[NUMRI_LEXUESVE];
    for (int r = 0; r < NUMRI_LEXUESVE; r++) {
        lexuesit[r] = fork();
        if (lexuesit[r] < 0) { perror("fork"); exit(1); }
        if (lexuesit[r] == 0) { procesi_lexues(b, r); _exit(0); }
    }

    pid_t p1 = fork();
    if (p1 < 0) { perror("fork"); exit(1); }
    if (p1 == 0) { procesi_shkrues(b, 1, 1, n); _exit(0); }

    pid_t p2 = fork();
    if (p2 < 0) { perror("fork"); exit(1); }
    if (p2 == 0) { procesi_shkrues(b, 2, 0, n); _exit(0); }

    int femijet_ok = 1;
    if (!prit(p1)) femijet_ok = 0;
    if (!prit(p2)) femijet_ok = 0;
    atomic_store(&b->shkruesit_perfunduan, 1);
    for (int r = 0; r < NUMRI_LEXUESVE; r++)
        if (!prit(lexuesit[r])) femijet_ok = 0;

    if (!femijet_ok) {
        fprintf(stderr, "GABIM: nje proces femije nuk perfundoi normalisht\n");
        exit(1);
    }

    long A = b->llogaria_A, B = b->llogaria_B;
    printf("\n  Gjendja perfundimtare: A = %ld, B = %ld, A+B = %ld\n", A, B, A + B);
    printf("  Vlera e pritur:        A = %ld, B = %ld, A+B = %ld\n",
           BALANCA_FILLESTARE, BALANCA_FILLESTARE, SHUMA_TOTALE);
    printf("  Diferenca:             A: %+ld, B: %+ld, totali: %+ld euro\n",
           A - BALANCA_FILLESTARE, B - BALANCA_FILLESTARE, A + B - SHUMA_TOTALE);

    long gabim = 0;
    for (int r = 0; r < NUMRI_LEXUESVE; r++) {
        printf("  [R%d] auditori: %ld lexime, %ld jokonsistente (A+B != %ld)\n",
               r + 1, b->lexime_gjithsej[r], b->lexime_jokonsistente[r], SHUMA_TOTALE);
        gabim += b->lexime_jokonsistente[r];
    }

    int ok = (A == BALANCA_FILLESTARE && B == BALANCA_FILLESTARE && gabim == 0);
    printf("\n  REZULTATI: %s\n", ok
           ? "KORREKT - nuk ka race condition."
           : "GABIM - race condition! Te dhenat e perbashketa jane korruptuar.");

    sem_close(rw_mutex);
    sem_close(mutex);
    munmap((void *)b, sizeof(Banka));
    return ok;
}

int main(int argc, char *argv[]) {
    const char *menyra = argc > 1 ? argv[1] : "te_dyja";
    int n = argc > 2 ? atoi(argv[2]) : N_PARAZGJEDHUR;
    if (n <= 0) n = N_PARAZGJEDHUR;

    setvbuf(stdout, NULL, _IOLBF, 0);

    if (strcmp(menyra, "race") == 0) {
        ekzekuto(0, n);
    } else if (strcmp(menyra, "zgjidhje") == 0) {
        ekzekuto(1, n);
    } else if (strcmp(menyra, "te_dyja") == 0) {
        ekzekuto(0, n);
        ekzekuto(1, n);
    } else {
        fprintf(stderr, "Perdorimi: %s [race|zgjidhje|te_dyja] [N]\n", argv[0]);
        return 1;
    }
    printf("\n");
    return 0;
}
