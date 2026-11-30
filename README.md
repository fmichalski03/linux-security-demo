# Linux Security Demo — seccomp i namespaces

Projekt demonstracyjny na przedmiot „Systemy operacyjne i aplikacje dla systemów wbudowanych”.
Temat 6: ograniczanie i rozszerzanie funkcjonalności OS.

## Cel

Pokazanie, że Linux może ograniczać wywołania systemowe konkretnego procesu bez zmiany jego logiki oraz izolować wybrane zasoby w ramach wspólnego jądra. Program wykonuje rzeczywiste operacje, a wyniki nie są symulowane.

## Wymagania i instalacja

Zalecane środowisko: Ubuntu 24.04 LTS na maszynie wirtualnej lub natywny Linux (x86-64/ARM64). Kernel musi obsługiwać seccomp filters i UTS namespaces. Do części UTS potrzebne są uprawnienia administratora (CAP_SYS_ADMIN w odpowiedniej przestrzeni użytkownika). Seccomp nie wymaga roota.

```bash
sudo apt update
sudo apt install -y build-essential libseccomp-dev util-linux
```

W katalogu projektu:

```bash
make
make test
```

Jeżeli korzystasz z Windowsa, zalecana jest maszyna wirtualna z Ubuntu. WSL 2 może działać, ale przed prezentacją sprawdź oba demo; WSL 1 nie jest zalecany. Nie uruchamiaj demonstracji w ograniczonym kontenerze, który może już blokować wybrane operacje lub tworzenie namespaces.

## Demo 1: Seccomp

Uruchom jako zwykły użytkownik (bez sudo):

```bash
./sandbox --profile default
./sandbox --profile no-sockets
./sandbox --profile local-only
```

Możesz również uruchomić wszystkie profile oraz automatyczne porównanie rzeczywistych wyników:

```bash
make demo
```

| Operacja | default | no-sockets | local-only |
|---|---|---|---|
| Odczyt `/etc/os-release` (`openat`, `read`) | OK | OK | OK |
| Zapis na stdout (`write`) | OK | OK | OK |
| `socket(AF_INET, ...)` | OK | BLOCKED | BLOCKED |
| `socket(AF_UNIX, ...)` | OK | BLOCKED | OK |

- `default`: program nie nakłada dodatkowego filtra. Nie usuwa filtrów odziedziczonych po procesie nadrzędnym.
- `no-sockets`: blokuje wywołanie `socket()` niezależnie od argumentów, zwracając EPERM.
- `local-only`: w wywołaniu `socket()` blokuje wszystkie domeny różne od AF_UNIX, w tym AF_INET i AF_INET6. Demo testuje IPv4 i UNIX. Nie tworzy połączenia ani nie wysyła pakietów.

Każdy profil jest uruchamiany w osobnym procesie, ponieważ aktywnego filtra nie można po prostu usunąć. Program pokazuje stan seccomp (`PR_GET_SECCOMP`) przed instalacją filtra i po niej, klasyfikuje wyniki oraz zwraca niezerowy kod zakończenia, jeżeli zachowanie różni się od oczekiwań. Na zwykłym Linuxie stan przechodzi z 0 do 2 dla profili ograniczonych; w kontenerze może już wynosić 2.

`EPERM` oznacza odmowę wykonania operacji. Sam kod błędu nie stanowi dowodu, że pochodzi z seccomp — dlatego porównujemy profil bazowy z profilami ograniczonymi w tym samym środowisku.

### Jak działa filtr?

`seccomp_init(SCMP_ACT_ALLOW)` ustala domyślną decyzję ALLOW (denylist). `seccomp_rule_add()` dodaje regułę, `seccomp_load()` instaluje filtr w jądrze. Dla local-only `SCMP_A0(SCMP_CMP_NE, AF_UNIX, 0)` sprawdza pierwszy argument wywołania socket: czy domena jest różna od AF_UNIX. `PR_SET_NO_NEW_PRIVS` pozwala zainstalować filtr bez uprawnień administratora; nie usuwa posiadanych uprawnień. `seccomp_release()` zwalnia dane biblioteki, ale nie usuwa aktywnego filtra z jądra.

### Ograniczenia

To demonstrator, a nie pełny sandbox. Filtry blokują tylko wskazany syscall, a nie wszystkie drogi komunikacji sieciowej. Nie zamykają wcześniej otwartych deskryptorów, nie blokują np. `socketpair()` i nie analizują treści danych wskazywanych przez wskaźniki. UNIX sockets mogą komunikować się z innymi lokalnymi usługami, a te mogą mieć dostęp do sieci. Allowlist i inne mechanizmy (namespaces, capabilities, LSM) są potrzebne w bardziej rozbudowanych politykach. Test IPv4 sprawdza tworzenie gniazda, a nie połączenie z Internetem.

## Demo 2: UTS namespace

```bash
make namespaces
```

Skrypt pokazuje nazwę hosta oraz identyfikator UTS przed wejściem, wewnątrz nowej przestrzeni i po powrocie. Zmienia hostname tylko po upewnieniu się, że przestrzeń nazw jest inna. Jeśli `unshare` nie zadziała, skrypt kończy się błędem bez zmiany nazwy hosta systemu głównego.

Wariant ręczny (na przygotowanej VM):

```bash
hostname
readlink /proc/self/ns/uts
sudo unshare --uts bash
```

Dopiero po pomyślnym wejściu do nowej powłoki:

```bash
readlink /proc/self/ns/uts
hostname sandbox-demo
hostname
exit
```

Po powrocie:

```bash
hostname
readlink /proc/self/ns/uts
```

Jeżeli `unshare` zgłasza błąd, nie wykonuj `hostname sandbox-demo` w pierwotnej powłoce. UTS izoluje nazwę hosta, nie izoluje samodzielnie pozostałych zasobów.

## Testy i kompilacja

```bash
make test       # 12 wyników operacji i walidacja błędnego profilu
make demo       # trzy profile i tabela z rzeczywistych wyników
make namespaces # test izolacji UTS, wymaga sudo w zwykłym systemie
make clean      # usuwa plik wykonywalny
```

Na potrzeby nagrania można ustawić większą czcionkę terminala i wcześniej wykonać `sudo -v` (żeby hasło nie przerwało demonstracji). Kolory są włączane automatycznie w terminalu; `NO_COLOR=1 make demo` je wyłącza.

## Scenariusz live demo i nagrania (do 3 minut)

| Czas | Polecenie / działanie | Co wyjaśnić |
|---|---|---|
| 0:00–0:25 | `./sandbox --profile default` | Cztery operacje działają, brak dodatkowego filtra. |
| 0:25–0:55 | `./sandbox --profile no-sockets` | Jądro zwraca EPERM dla obu socketów; plik i terminal nadal działają. |
| 0:55–1:25 | `./sandbox --profile local-only` | Filtrowanie argumentu: AF_UNIX dozwolone, AF_INET zablokowane. |
| 1:25–1:50 | `make demo` | Automatyczna tabela wyników, porównanie polityk. |
| 1:50–2:30 | `make namespaces` | Inny identyfikator UTS; hostname głównego systemu bez zmian. |
| 2:30–2:55 | `make test` i wniosek | Testy, seccomp kontroluje syscalle, namespaces izolują zasoby. |

Przed nagrywaniem skompiluj kod, sprawdź wszystkie polecenia i przygotuj terminal. Nagranie zapisz jako `recordings/demo.mp4` (maks. 3 minuty). Slajdy umieść w `presentation/slides.pdf`. Opublikuj źródła przed terminem prezentacji.

## Wkład własny

W porównaniu z pojedynczym przykładem blokowania syscalla projekt zawiera trzy wybierane profile, filtrowanie argumentu, rzeczywiste testy czterech operacji, automatyczną tabelę porównawczą oraz sprawdzenie oczekiwanych wyników. Skrypt UTS porównuje także identyfikatory przestrzeni nazw i sprawdza, czy stan środowiska głównego pozostał niezmieniony.

## Dokumentacja

- Linux kernel — Seccomp BPF: https://docs.kernel.org/userspace-api/seccomp_filter.html
- seccomp(2): https://man7.org/linux/man-pages/man2/seccomp.2.html
- seccomp_rule_add(3): https://man7.org/linux/man-pages/man3/seccomp_rule_add.3.html
- unshare(1): https://man7.org/linux/man-pages/man1/unshare.1.html
- uts_namespaces(7): https://man7.org/linux/man-pages/man7/uts_namespaces.7.html
