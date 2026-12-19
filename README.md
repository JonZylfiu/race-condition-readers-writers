# Race condition mes dy proceseve – zgjidhja me problemin Lexues–Shkrues

## Përshkrimi i problemit

Një bankë ka dy llogari, **A** dhe **B** (100 000 € secila), të ruajtura në
**memorie të përbashkët** (`mmap` me `MAP_SHARED`) mes proceseve të krijuara me `fork()`.

| Procesi | Roli | Çfarë bën |
|---|---|---|
| **P1** | shkrues | transferon 1 € nga A → B, N herë |
| **P2** | shkrues | transferon 1 € nga B → A, N herë |
| R1, R2 | lexues (auditorë) | lexojnë A dhe B dhe kontrollojnë që `A + B == 200 000` |

Meqë P1 dhe P2 bëjnë numër të barabartë transferesh në drejtime të kundërta,
në fund duhet të kemi përsëri **A = 100 000, B = 100 000**.

Çdo transfer është një seksion kritik i tipit *lexo → modifiko → shkruaj*:

```c
long a = b->llogaria_A;      // 1. lexo
long bb = b->llogaria_B;
b->llogaria_A = a - 1;       // 2. shkruaj A  (gjendje e ndërmjetme!)
b->llogaria_B = bb + 1;      // 3. shkruaj B
```

### Pse ndodh race condition?

1. **Lost update** – P1 dhe P2 lexojnë të njëjtën vlerë të A, secili e ndryshon
   dhe e shkruan; shkrimi i njërit mbishkruan shkrimin e tjetrit. Para
   "krijohen" ose "zhduken".
2. **Lexim jokonsistent** – auditori lexon pikërisht pasi A është ndryshuar por
   B jo ende, dhe sheh `A + B ≠ 200 000`.

Rezultati varet nga renditja e planifikimit të proceseve nga OS-i – kjo është
pikërisht përkufizimi i *race condition*.

## Zgjidhja: problemi klasik Lexues–Shkrues (Readers–Writers)

Situata jonë përputhet saktësisht me problemin klasik **Lexues–Shkrues**
(Courtois, Heymans, Parnas, 1971): disa procese vetëm lexojnë të dhënat
(auditorët), të tjerët i modifikojnë (P1, P2). Rregullat:

* shumë **lexues** mund të lexojnë **njëkohësisht**;
* një **shkrues** ka qasje **ekskluzive** – asnjë lexues dhe asnjë shkrues tjetër.

Implementohet varianti i parë (me përparësi për lexuesit) me dy semaforë:

```text
semafor rw_mutex = 1;   // qasje ekskluzive për shkruesit
semafor mutex    = 1;   // mbron read_count
int read_count   = 0;

SHKRUESI:                       LEXUESI:
  wait(rw_mutex);                 wait(mutex);
    ... shkruaj ...                 read_count++;
  signal(rw_mutex);                 if (read_count == 1) wait(rw_mutex);
                                  signal(mutex);
                                    ... lexo ...
                                  wait(mutex);
                                    read_count--;
                                    if (read_count == 0) signal(rw_mutex);
                                  signal(mutex);
```

Përdoren semaforë POSIX me emër (`sem_open`), që punojnë si në Linux ashtu edhe në macOS,
dhe trashëgohen nga proceset fëmijë përmes `fork()`.

## Kompilimi dhe ekzekutimi

```bash
make
```

```bash
./race_condition            # të dyja: pa sinkronizim, pastaj me zgjidhjen
```

```bash
./race_condition race 20000      # vetëm demonstrimi i race condition
```

```bash
./race_condition zgjidhje 20000  # vetëm zgjidhja Lexues–Shkrues
```

Argumenti i dytë (opsional) është numri N i transfereve për secilin shkrues.

## Shembull i rezultatit

```text
 PA SINKRONIZIM - demonstrimi i RACE CONDITION
  Gjendja perfundimtare: A = 118737, B = 112226, A+B = 230963
  Vlera e pritur:        A = 100000, B = 100000, A+B = 200000
  [R1] auditori: 247 lexime, 222 jokonsistente
  REZULTATI: GABIM - race condition!

 ME SINKRONIZIM - zgjidhja Lexues-Shkrues (semafore)
  Gjendja perfundimtare: A = 100000, B = 100000, A+B = 200000
  [R1] auditori: 1723 lexime, 0 jokonsistente
  REZULTATI: KORREKT - nuk ka race condition.
```

Vlerat e sakta në versionin pa sinkronizim ndryshojnë nga një ekzekutim në
tjetrin – kjo e tregon natyrën jo-deterministe të race condition.
