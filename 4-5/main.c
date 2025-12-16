#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <semaphore.h>
#include <signal.h>
#include <pthread.h>
#include <time.h>

struct SharedMemory { // struct used for share info in shared memory between threads (mostly librarian and reader threads)
    size_t* books;
    sem_t* book_sem;
    sem_t *notifications;
    size_t** wait_list;
    sem_t wake_up;
    pthread_mutex_t mutex;
    size_t exit;
    size_t N;
    size_t M;
};

struct SharedMemory shared_mem = {0};

void handler(int signal) { // signal handler
    shared_mem.exit = 1;
    sem_post(&shared_mem.wake_up);
    for (size_t i = 0; i < shared_mem.M; ++i) {
        sem_post(&shared_mem.notifications[i]);
    }
    const char msg[] = "\n\nFinishing the program...\n\n";
    write(2, msg, sizeof(msg) - 1);
}

void* librarian(void* arg) { // the one and only task for this thread is to publicly notify readers about not occupied books, which they wanted to read
    printf("Welcome, sir librarian! (TID: %lu)\n", pthread_self());
    while (!shared_mem.exit) {
        sem_wait(&shared_mem.wake_up);
        if(shared_mem.exit) break;
        pthread_mutex_lock(&shared_mem.mutex);
        for (size_t i = 0; i < shared_mem.N; ++i) {
            if (sem_trywait(&shared_mem.book_sem[i]) == 0) {
                for (size_t j = 0; j < shared_mem.M; ++j) {
                    if (shared_mem.wait_list[j][i]) {
                        shared_mem.wait_list[j][i] = 0;
                        sem_post(&shared_mem.notifications[j]);
                        printf("Librarian notifies reader #%ld that book #%ld is free!\n", i + 1, j + 1);
                        break;
                    }
                }
                sem_post(&shared_mem.book_sem[i]);
            }
        }
        pthread_mutex_unlock(&shared_mem.mutex);
    }
    printf("Sir librarian said \"Goodbye\" to this cruel world!\n"); // librarian process was closed
    return NULL;
}
void* reader(void* arg) {
    int num = *(int*)arg;
    free(arg);
    srand(time(NULL)+pthread_self()); // for generating random numbers
    printf("Sir reader #%d (TID: %lu) here to say his word!\n", num + 1, pthread_self());
    while (!shared_mem.exit) {
        size_t k = rand() % 3 + 1;
        int demanded_books[3] = {-1, -1, -1};
        for (size_t i = 0; i < k; ++i) {
            int book = 0;
            book = rand() % shared_mem.N;
            while (i > 0 && (book == demanded_books[0] || (i > 1 && book == demanded_books[1]))) {
                book = rand() % shared_mem.N;
            }
            demanded_books[i] = book;
        }
        printf("Sir reader #%d demands book #%ld!\n", num +1, k); // reader needs a book by specified number
        for (size_t i = 0; i < k; ++i) printf("%d ", demanded_books[i] + 1); printf("\n");
        int taken_books[3] = {-1, -1, -1};
        size_t taken_count = 0;
        size_t wait_count = 0;
        pthread_mutex_lock(&shared_mem.mutex);
        for (size_t i = 0; i < k; ++i) {
            size_t book = demanded_books[i];
            if (sem_trywait(&shared_mem.book_sem[book]) == 0) {
                shared_mem.books[book] = pthread_self();
                taken_books[taken_count++] = book;
                printf("Sir reader #%d took book #%ld right here, right now!\n", num + 1, book +1);
            } else if (!shared_mem.wait_list[num][book]) {
                shared_mem.wait_list[num][book] = 1;
                wait_count++;
                printf("Sir reader #%d waiting his book #%ld! \"How long should I wait!\"\n", num + 1, book + 1);
            }
        }
        if (wait_count > 0) sem_post(&shared_mem.wake_up);
        pthread_mutex_unlock(&shared_mem.mutex);
        if (taken_count > 0) {
            size_t time = rand() % 5 + 2;
            printf("Sir reader #%d reads %ld books %ld seconds! Wow!\n", num + 1, taken_count, time);
            sleep(time);
            pthread_mutex_lock(&shared_mem.mutex);
            for (size_t i = 0; i < taken_count; ++i) {
                size_t book = taken_books[i];
                shared_mem.books[book] = 0;
                sem_post(&shared_mem.book_sem[book]);
                printf("Sir reader #%d decided to return book #%ld! \"But it was my favorite one!\"\n", num + 1, book + 1);
            }
            sem_post(&shared_mem.wake_up);
            pthread_mutex_unlock(&shared_mem.mutex);
        }
        while (1) {
            size_t waiting = 0;
            pthread_mutex_lock(&shared_mem.mutex);
            for (size_t i = 0; i < shared_mem.N; ++i) {
                if (shared_mem.wait_list[num][i]) {
                    waiting = 1;
                    break;
                }
            }
            pthread_mutex_unlock(&shared_mem.mutex);
            if (!waiting) break;
            sem_wait(&shared_mem.notifications[num]);
            if (shared_mem.exit) break;
            pthread_mutex_lock(&shared_mem.mutex);
            for (size_t i = 0; i < shared_mem.N; ++i) {
                if (shared_mem.wait_list[num][i] && sem_trywait(&shared_mem.book_sem[i]) == 0) {
                    shared_mem.books[i] = pthread_self();
                    shared_mem.wait_list[num][i] = 0;
                    printf("Sir reader #%d took book #%ld after he was notified! \" Hurray! I was waiting for this one my entire life!\"\n", num + 1, i + 1);
                    size_t read_time = rand() % 5 + 2;
                    pthread_mutex_unlock(&shared_mem.mutex);
                    sleep(read_time);
                    pthread_mutex_lock(&shared_mem.mutex);
                    shared_mem.books[i] = 0;
                    sem_post(&shared_mem.book_sem[i]);
                    printf("Sir reader #%d returned book #%ld after he read it! \"Woah! What a book!\"\n", num + 1, i + 1);
                    sem_post(&shared_mem.wake_up);
                }
            }
            pthread_mutex_unlock(&shared_mem.mutex);
        }
        if (!shared_mem.exit) sleep(rand() % 3 + 1);
    }
    printf("Sir reader #%d decided to move forward... Goodbye!\n", num + 1);
    return NULL;
}
int main() {
    printf("Enter number of books (parameter N): ");
    scanf("%ld", &shared_mem.N);
    printf("Enter number of readers (parameter M): ");
    scanf("%ld", &shared_mem.M);
    printf("THE Library:\nBooks: %ld,\nReaders: %ld\n", shared_mem.N, shared_mem.M);
    printf("To finish the program press Ctrl + C...\n\n");

    shared_mem.books = (size_t*) malloc(shared_mem.N * sizeof(size_t));
    shared_mem.book_sem = (sem_t*) malloc(shared_mem.N * sizeof(sem_t));
    shared_mem.notifications = (sem_t*) malloc(shared_mem.M * sizeof(sem_t));
    shared_mem.wait_list = (size_t**) malloc(shared_mem.M * sizeof(size_t*));
    for (size_t i = 0; i < shared_mem.M; ++i) {
        shared_mem.wait_list[i] = (size_t*) malloc(shared_mem.N * sizeof(size_t));
    }

    struct sigaction s = {0};
    s.sa_handler = handler;
    sigaction(SIGINT, &s, NULL);
    sigaction(SIGTERM, &s, NULL);

    shared_mem.exit = 0;
    pthread_mutex_init(&shared_mem.mutex, NULL);
    sem_init(&shared_mem.wake_up, 0, 0);
    for (size_t i = 0; i < shared_mem.M; ++i) {
        sem_init(&shared_mem.notifications[i], 0, 0);
    }
    for (size_t i = 0; i < shared_mem.N; ++i) {
        shared_mem.books[i] = 0;
        sem_init(&shared_mem.book_sem[i], 0, 1);
    }
    for (size_t i = 0; i < shared_mem.M; ++i) {
        for (size_t j = 0; j < shared_mem.N; ++j) {
            shared_mem.wait_list[i][j] = 0;
        }
    }
    pthread_t lib_thread;
    pthread_create(&lib_thread, NULL, librarian, NULL);
    pthread_t* reader_threads = (pthread_t*) malloc(shared_mem.M * sizeof(pthread_t));
    for (size_t i = 0; i < shared_mem.M; ++i) {
        int* num = malloc(sizeof(int));
        *num = i;
        pthread_create(&reader_threads[i], NULL, reader, num);
    }
    pthread_join(lib_thread, NULL);
    for (size_t i = 0; i < shared_mem.M; ++i) {
        pthread_join(reader_threads[i], NULL);
    }
    pthread_mutex_destroy(&shared_mem.mutex);
    sem_destroy(&shared_mem.wake_up);
    for (size_t i = 0; i < shared_mem.M; ++i) {
        sem_destroy(&shared_mem.notifications[i]);
    }
    for (size_t i = 0; i < shared_mem.N; ++i) {
        sem_destroy(&shared_mem.book_sem[i]);
    }

    free(shared_mem.books);
    free(shared_mem.book_sem);
    free(shared_mem.notifications);
    for (size_t i = 0; i < shared_mem.M; ++i) {
        free(shared_mem.wait_list[i]);
    }
    free(shared_mem.wait_list);
    free(reader_threads);

    return 0;
}