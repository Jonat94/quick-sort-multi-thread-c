#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <mqueue.h>
#include <errno.h>

// Taille du tableau à trier
#define ARRAY_SIZE 10

// File de messages POSIX
mqd_t mq;

// Sémaphore pour la synchronisation
sem_t semaphore;

// Condition pour la terminaison du programme
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

// Tableau global à trier
int array[ARRAY_SIZE];

// Structure de la tâche (bornes d'un sous-tableau à trier)
typedef struct
{
    int low;
    int high;
} Task;

// Prototype de la fonction quicksort
void quicksort(int *arr, int low, int high);

// Fonction de partitionnement du quicksort
int partition(int *arr, int low, int high)
{
    int pivot = arr[high];
    int i = low - 1;
    for (int j = low; j < high; j++)
    {
        if (arr[j] <= pivot)
        {
            i++;
            int temp = arr[i];
            arr[i] = arr[j];
            arr[j] = temp;
        }
    }
    int temp = arr[i + 1];
    arr[i + 1] = arr[high];
    arr[high] = temp;
    return i + 1;
}

// Fonction exécutée par chaque thread
void *thread_func(void *arg)
{
    Task task;

    while (1)
    {
        // Récupérer la tâche de la file de messages
        if (mq_receive(mq, (char *)&task, sizeof(Task), NULL) == -1)
        {
            perror("mq_receive");
            continue;
        }

        // Partitionner le sous-tableau
        if (task.low < task.high)
        {
            int pivot = partition(array, task.low, task.high);

            // Ajouter les sous-tâches dans la file si nécessaire
            Task left_task = {task.low, pivot - 1};
            Task right_task = {pivot + 1, task.high};

            if (mq_send(mq, (const char *)&left_task, sizeof(Task), 0) == -1)
            {
                perror("mq_send");
            }
            if (mq_send(mq, (const char *)&right_task, sizeof(Task), 0) == -1)
            {
                perror("mq_send");
            }
        }

        // Décrémenter le sémaphore si le sous-tableau a un seul élément
        sem_post(&semaphore);
    }

    return NULL;
}

// Fonction principale
int main()
{
    // Initialiser le tableau avec des valeurs aléatoires
    for (int i = 0; i < ARRAY_SIZE; i++)
    {
        array[i] = rand() % 1000;
    }

    // Initialiser la file de messages
    struct mq_attr attr;
    attr.mq_flags = 0;
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = sizeof(Task);
    attr.mq_curmsgs = 0;

    mq = mq_open("/task_queue", O_CREAT | O_RDWR, 0644, &attr);
    if (mq == (mqd_t)-1)
    {
        perror("mq_open");
        exit(1);
    }

    // Initialiser le sémaphore avec la taille du tableau
    sem_init(&semaphore, 0, ARRAY_SIZE);

    // Créer les threads
    pthread_t threads[4];
    for (int i = 0; i < 4; i++)
    {
        if (pthread_create(&threads[i], NULL, thread_func, NULL) != 0)
        {
            perror("pthread_create");
            exit(1);
        }
    }

    // Ajouter la première tâche dans la file
    Task initial_task = {0, ARRAY_SIZE - 1};
    if (mq_send(mq, (const char *)&initial_task, sizeof(Task), 0) == -1)
    {
        perror("mq_send");
        exit(1);
    }

    // Attendre la fin du tri
    sem_wait(&semaphore); // Attendre que le sémaphore atteigne zéro

    // Signaler à tous les threads que le tri est terminé
    pthread_mutex_lock(&mutex);
    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);

    // Annuler et attendre la fin des threads
    for (int i = 0; i < 4; i++)
    {
        pthread_cancel(threads[i]);
        pthread_join(threads[i], NULL);
    }

    // Fermer la file de messages
    mq_close(mq);
    mq_unlink("/task_queue");

    // Détruire le sémaphore
    sem_destroy(&semaphore);

    // Afficher le tableau trié
    for (int i = 0; i < ARRAY_SIZE; i++)
    {
        printf("%d ", array[i]);
    }
    printf("\n");

    return 0;
}
