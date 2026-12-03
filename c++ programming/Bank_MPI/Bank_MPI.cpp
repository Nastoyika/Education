#include <mpi.h>

#include <iostream>
#include <deque>
#include <vector>
#include <thread>
#include <chrono>
#include <iomanip>
#include <string>

using namespace std;


// Типы сообщений MPI
const int TAG_DEPOSIT = 1;
const int TAG_WITHDRAW = 2;
const int TAG_RESPONSE = 3;
const int TAG_DONE = 4;


// Результат выполнения операции
const int RESPONSE_SUCCESS = 1;
const int RESPONSE_BANKRUPT = -1;


// Состояние клиентского процесса
const int CLIENT_ACTIVE = 0;
const int CLIENT_WAITING = 1;
const int CLIENT_FINISHED = 2;


// Неснижаемый остаток банка.
// Эти 10 денежных единиц нельзя выдавать клиентам.
const double RESERVE = 10.0;


// Тип операции клиента
enum class OperationType
{
    Deposit,
    Withdraw
};


// Операция клиента
struct Operation
{
    OperationType type;
    double amount;
};


// Заявка на снятие, ожидающая выполнения
struct PendingWithdrawal
{
    int client_rank;
    double amount;
    long long sequence;
};


// Отправка ответа клиенту
void sendResponse(
    int client_rank,
    int result,
    double balance)
{
    // В одном сообщении передаются:
    // [0] — код результата;
    // [1] — текущий баланс банка.
    double response[2];

    response[0] = static_cast<double>(result);
    response[1] = balance;

    MPI_Send(
        response,
        2,
        MPI_DOUBLE,
        client_rank,
        TAG_RESPONSE,
        MPI_COMM_WORLD
    );
}


// Расчёт суммы, которую банк реально может выдать
double getAvailableMoney(double balance)
{
    double available =
        balance - RESERVE;

    if (available < 0.0)
    {
        available = 0.0;
    }

    return available;
}


// Вывод состояния счёта
void printBankState(double balance)
{
    cout
        << "    Balance = "
        << balance
        << ", reserve = "
        << RESERVE
        << ", available = "
        << getAvailableMoney(balance)
        << endl;
}


// Обслуживание очереди по правилу FCFS
void processFCFSQueue(
    deque<PendingWithdrawal>& queue,
    double& balance,
    vector<int>& client_state)
{
    // При FCFS рассматривается только первая заявка.
    // Следующие заявки не могут её обойти.
    while (!queue.empty())
    {
        PendingWithdrawal request =
            queue.front();

        double available =
            getAvailableMoney(balance);


        // Недостаточно выдаваемых средств для первой заявки
        if (request.amount > available)
        {
            break;
        }


        // Снятие денежных средств
        balance -= request.amount;


        cout
            << "[BANK] FCFS withdrawal approved: client "
            << request.client_rank
            << ", amount = "
            << request.amount
            << endl;

        printBankState(balance);


        // Клиент снова становится активным
        client_state[request.client_rank] =
            CLIENT_ACTIVE;


        // Отправка подтверждения клиенту
        sendResponse(
            request.client_rank,
            RESPONSE_SUCCESS,
            balance
        );


        // Удаление обработанной заявки
        queue.pop_front();
    }
}


// Обслуживание заявок без FCFS
void processNonFCFSQueue(
    deque<PendingWithdrawal>& queue,
    double& balance,
    vector<int>& client_state)
{
    bool operation_completed = true;


    // Поиск любой заявки, для которой хватает выдаваемых денег
    while (operation_completed)
    {
        operation_completed = false;


        double available =
            getAvailableMoney(balance);


        for (
            auto iterator = queue.begin();
            iterator != queue.end();
            iterator++
            )
        {
            if (iterator->amount <= available)
            {
                PendingWithdrawal request =
                    *iterator;


                // Снятие денежных средств
                balance -= request.amount;


                cout
                    << "[BANK] Withdrawal approved WITHOUT FCFS: client "
                    << request.client_rank
                    << ", amount = "
                    << request.amount
                    << endl;

                printBankState(balance);


                // Клиент снова может продолжить работу
                client_state[request.client_rank] =
                    CLIENT_ACTIVE;


                sendResponse(
                    request.client_rank,
                    RESPONSE_SUCCESS,
                    balance
                );


                // Удаление заявки из очереди
                queue.erase(iterator);


                operation_completed = true;

                break;
            }
        }
    }
}


// Проверка наличия выполняемой заявки
bool canProcessWaitingRequest(
    const deque<PendingWithdrawal>& queue,
    double balance,
    int mode)
{
    if (queue.empty())
    {
        return false;
    }


    double available =
        getAvailableMoney(balance);


    // FCFS
    if (mode == 1)
    {
        return
            queue.front().amount
            <= available;
    }


    // Без FCFS
    for (const PendingWithdrawal& request :
        queue)
    {
        if (request.amount <= available)
        {
            return true;
        }
    }


    return false;
}


// Проверка условия банкротства
bool checkBankruptcy(
    const deque<PendingWithdrawal>& queue,
    const vector<int>& client_state,
    double balance,
    int mode)
{
    if (queue.empty())
    {
        return false;
    }


    bool has_waiting_clients = false;


    // Банкротство фиксируется только тогда,
    // когда среди незавершённых клиентов не осталось активных.
    //
    // Это означает, что все оставшиеся клиенты заблокированы
    // на операциях снятия и нового пополнения уже прийти не может.
    for (
        int rank = 1;
        rank < static_cast<int>(client_state.size());
        rank++
        )
    {
        if (
            client_state[rank]
            == CLIENT_ACTIVE
            )
        {
            return false;
        }


        if (
            client_state[rank]
            == CLIENT_WAITING
            )
        {
            has_waiting_clients = true;
        }
    }


    if (!has_waiting_clients)
    {
        return false;
    }


    // Если какую-либо заявку ещё можно выполнить,
    // банкротство пока не наступило.
    if (
        canProcessWaitingRequest(
            queue,
            balance,
            mode
        )
        )
    {
        return false;
    }


    return true;
}


// Завершение ожидающих клиентов при банкротстве
void stopWaitingClients(
    deque<PendingWithdrawal>& queue,
    double balance)
{
    while (!queue.empty())
    {
        PendingWithdrawal request =
            queue.front();

        queue.pop_front();


        sendResponse(
            request.client_rank,
            RESPONSE_BANKRUPT,
            balance
        );
    }
}


// Работа процесса банка
void runBank(
    int process_count,
    int mode,
    int scenario)
{
    // Начальный баланс состоит только из неснижаемого остатка.
    //
    // Эти 10 единиц существуют в банке,
    // но выдать их клиентам нельзя.
    double balance = RESERVE;


    deque<PendingWithdrawal>
        withdrawal_queue;


    // Состояние каждого клиентского процесса
    vector<int> client_state(
        process_count,
        CLIENT_ACTIVE
    );


    // Процесс 0 является банком
    client_state[0] =
        CLIENT_FINISHED;


    long long sequence = 0;


    int finished_clients = 0;

    const int client_count =
        process_count - 1;


    bool bankrupt = false;


    cout << fixed << setprecision(2);

    cout << endl;

    cout
        << "============================================"
        << endl;

    cout
        << "              BANK STARTED"
        << endl;

    cout
        << "============================================"
        << endl;


    cout
        << "[BANK] Clients: "
        << client_count
        << endl;


    if (mode == 1)
    {
        cout
            << "[BANK] Queue mode: FCFS"
            << endl;
    }
    else
    {
        cout
            << "[BANK] Queue mode: non-FCFS"
            << endl;
    }


    if (scenario == 0)
    {
        cout
            << "[BANK] Scenario: normal operation"
            << endl;
    }
    else
    {
        cout
            << "[BANK] Scenario: bankruptcy test"
            << endl;
    }


    cout
        << "[BANK] Protected reserve = "
        << RESERVE
        << endl;

    cout
        << "[BANK] Initial balance = "
        << balance
        << endl;

    cout
        << "[BANK] Initial available money = "
        << getAvailableMoney(balance)
        << endl;

    cout << endl;


    // Основной цикл работы банка
    while (
        finished_clients < client_count
        && !bankrupt
        )
    {
        MPI_Status status;


        // Ожидание сообщения от любого клиента
        MPI_Probe(
            MPI_ANY_SOURCE,
            MPI_ANY_TAG,
            MPI_COMM_WORLD,
            &status
        );


        int client_rank =
            status.MPI_SOURCE;

        int tag =
            status.MPI_TAG;


        // ----------------------------------------------------------
        // Пополнение счёта
        // ----------------------------------------------------------

        if (tag == TAG_DEPOSIT)
        {
            double amount;


            MPI_Recv(
                &amount,
                1,
                MPI_DOUBLE,
                client_rank,
                TAG_DEPOSIT,
                MPI_COMM_WORLD,
                MPI_STATUS_IGNORE
            );


            balance += amount;


            cout
                << "[BANK] Deposit: client "
                << client_rank
                << ", amount = "
                << amount
                << endl;

            printBankState(balance);


            // Подтверждение пополнения
            sendResponse(
                client_rank,
                RESPONSE_SUCCESS,
                balance
            );


            // После пополнения повторно проверяется очередь
            if (mode == 1)
            {
                processFCFSQueue(
                    withdrawal_queue,
                    balance,
                    client_state
                );
            }
            else
            {
                processNonFCFSQueue(
                    withdrawal_queue,
                    balance,
                    client_state
                );
            }
        }


        // ----------------------------------------------------------
        // Запрос на снятие
        // ----------------------------------------------------------

        else if (tag == TAG_WITHDRAW)
        {
            double amount;


            MPI_Recv(
                &amount,
                1,
                MPI_DOUBLE,
                client_rank,
                TAG_WITHDRAW,
                MPI_COMM_WORLD,
                MPI_STATUS_IGNORE
            );


            sequence++;


            cout
                << "[BANK] Withdrawal request: client "
                << client_rank
                << ", amount = "
                << amount
                << ", queue number = "
                << sequence
                << endl;


            double available =
                getAvailableMoney(balance);


            // ------------------------------------------------------
            // FCFS
            // ------------------------------------------------------

            if (mode == 1)
            {
                // Заявка выполняется сразу только в том случае,
                // если очередь пуста и выдаваемых средств достаточно.
                if (
                    withdrawal_queue.empty()
                    && amount <= available
                    )
                {
                    balance -= amount;


                    cout
                        << "[BANK] FCFS withdrawal approved: client "
                        << client_rank
                        << ", amount = "
                        << amount
                        << endl;

                    printBankState(balance);


                    sendResponse(
                        client_rank,
                        RESPONSE_SUCCESS,
                        balance
                    );
                }
                else
                {
                    withdrawal_queue.push_back(
                        {
                            client_rank,
                            amount,
                            sequence
                        }
                    );


                    client_state[client_rank] =
                        CLIENT_WAITING;


                    cout
                        << "[BANK] Client "
                        << client_rank
                        << " added to FCFS queue"
                        << endl;


                    // Отдельное сообщение, если причиной ожидания
                    // является защищённый резерв.
                    if (amount > available)
                    {
                        cout
                            << "[BANK] Requested "
                            << amount
                            << ", but only "
                            << available
                            << " can be issued."
                            << endl;

                        cout
                            << "[BANK] Reserve "
                            << RESERVE
                            << " cannot be used."
                            << endl;
                    }
                }
            }


            // ------------------------------------------------------
            // Без FCFS
            // ------------------------------------------------------

            else
            {
                if (amount <= available)
                {
                    balance -= amount;


                    cout
                        << "[BANK] Withdrawal approved WITHOUT FCFS: client "
                        << client_rank
                        << ", amount = "
                        << amount
                        << endl;

                    printBankState(balance);


                    sendResponse(
                        client_rank,
                        RESPONSE_SUCCESS,
                        balance
                    );
                }
                else
                {
                    withdrawal_queue.push_back(
                        {
                            client_rank,
                            amount,
                            sequence
                        }
                    );


                    client_state[client_rank] =
                        CLIENT_WAITING;


                    cout
                        << "[BANK] Client "
                        << client_rank
                        << " added to waiting list"
                        << endl;


                    cout
                        << "[BANK] Requested "
                        << amount
                        << ", but only "
                        << available
                        << " can be issued."
                        << endl;


                    cout
                        << "[BANK] Reserve "
                        << RESERVE
                        << " cannot be used."
                        << endl;
                }
            }
        }


        // ----------------------------------------------------------
        // Завершение клиента
        // ----------------------------------------------------------

        else if (tag == TAG_DONE)
        {
            MPI_Recv(
                nullptr,
                0,
                MPI_BYTE,
                client_rank,
                TAG_DONE,
                MPI_COMM_WORLD,
                MPI_STATUS_IGNORE
            );


            client_state[client_rank] =
                CLIENT_FINISHED;


            finished_clients++;


            cout
                << "[BANK] Client "
                << client_rank
                << " finished"
                << endl;
        }


        // ----------------------------------------------------------
        // Контроль банкротства
        // ----------------------------------------------------------

        if (
            checkBankruptcy(
                withdrawal_queue,
                client_state,
                balance,
                mode
            )
            )
        {
            bankrupt = true;


            cout << endl;

            cout
                << "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
                << endl;

            cout
                << "              BANKRUPTCY"
                << endl;

            cout
                << "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
                << endl;


            cout
                << "[BANK] All remaining clients are waiting for withdrawals."
                << endl;

            cout
                << "[BANK] No active client can make another deposit."
                << endl;

            cout
                << "[BANK] Balance = "
                << balance
                << endl;

            cout
                << "[BANK] Protected reserve = "
                << RESERVE
                << endl;

            cout
                << "[BANK] Money available for withdrawal = "
                << getAvailableMoney(balance)
                << endl;

            cout
                << "[BANK] Pending withdrawal requests:"
                << endl;


            for (
                const PendingWithdrawal& request :
                withdrawal_queue
                )
            {
                cout
                    << "       client "
                    << request.client_rank
                    << ": "
                    << request.amount
                    << endl;
            }


            cout
                << "[BANK] Remaining requests cannot be completed."
                << endl;

            cout
                << "[BANK] All waiting clients are stopped."
                << endl;


            // Разблокировка всех клиентов,
            // ожидающих ответа на снятие
            stopWaitingClients(
                withdrawal_queue,
                balance
            );
        }
    }


    cout << endl;


    if (!bankrupt)
    {
        cout
            << "============================================"
            << endl;

        cout
            << "          BANK FINISHED NORMALLY"
            << endl;

        cout
            << "============================================"
            << endl;


        cout
            << "[BANK] Final balance = "
            << balance
            << endl;

        cout
            << "[BANK] Protected reserve = "
            << RESERVE
            << endl;

        cout
            << "[BANK] Available money = "
            << getAvailableMoney(balance)
            << endl;
    }
    else
    {
        cout
            << "[BANK] Program finished because of bankruptcy."
            << endl;
    }
}


// Формирование действий клиента
vector<Operation> createClientOperations(
    int rank,
    int scenario)
{
    vector<Operation> operations;


    // --------------------------------------------------------------
    // Нормальный сценарий
    // --------------------------------------------------------------

    if (scenario == 0)
    {
        if (rank == 1)
        {
            operations =
            {
                {
                    OperationType::Withdraw,
                    120.0
                },

                {
                    OperationType::Deposit,
                    100.0
                },

                {
                    OperationType::Withdraw,
                    40.0
                }
            };
        }


        else if (rank == 2)
        {
            operations =
            {
                {
                    OperationType::Deposit,
                    70.0
                },

                {
                    OperationType::Deposit,
                    80.0
                },

                {
                    OperationType::Withdraw,
                    60.0
                }
            };
        }


        else if (rank == 3)
        {
            operations =
            {
                {
                    OperationType::Withdraw,
                    50.0
                },

                {
                    OperationType::Deposit,
                    60.0
                },

                {
                    OperationType::Withdraw,
                    30.0
                }
            };
        }


        else
        {
            operations =
            {
                {
                    OperationType::Deposit,
                    50.0
                },

                {
                    OperationType::Withdraw,
                    20.0
                }
            };
        }
    }


    // --------------------------------------------------------------
    // Сценарий банкротства
    // --------------------------------------------------------------
    //
    // Клиенты требуют больше средств, чем способны внести.
    // В некоторый момент все оставшиеся клиенты оказываются
    // заблокированными на снятии.
    // --------------------------------------------------------------

    else
    {
        if (rank == 1)
        {
            operations =
            {
                {
                    OperationType::Withdraw,
                    120.0
                }
            };
        }


        else if (rank == 2)
        {
            operations =
            {
                {
                    OperationType::Deposit,
                    70.0
                },

                {
                    OperationType::Withdraw,
                    100.0
                }
            };
        }


        else if (rank == 3)
        {
            operations =
            {
                {
                    OperationType::Withdraw,
                    50.0
                }
            };
        }


        else
        {
            operations =
            {
                {
                    OperationType::Withdraw,
                    100.0
                }
            };
        }
    }


    return operations;
}


// Работа клиентского процесса
void runClient(
    int rank,
    int scenario)
{
    vector<Operation> operations =
        createClientOperations(
            rank,
            scenario
        );


    // Небольшая начальная задержка задаёт
    // удобный для демонстрации порядок запросов.
    if (rank == 1)
    {
        this_thread::sleep_for(
            chrono::milliseconds(0)
        );
    }

    else if (rank == 3)
    {
        this_thread::sleep_for(
            chrono::milliseconds(20)
        );
    }

    else if (rank == 2)
    {
        this_thread::sleep_for(
            chrono::milliseconds(50)
        );
    }

    else
    {
        this_thread::sleep_for(
            chrono::milliseconds(
                30 + rank * 5
            )
        );
    }


    bool bank_is_bankrupt = false;


    // Последовательное выполнение действий клиента
    for (
        const Operation& operation :
        operations
        )
    {
        double amount =
            operation.amount;


        // Пополнение счёта
        if (
            operation.type
            == OperationType::Deposit
            )
        {
            cout
                << "[CLIENT "
                << rank
                << "] Deposit request: "
                << amount
                << endl;


            MPI_Send(
                &amount,
                1,
                MPI_DOUBLE,
                0,
                TAG_DEPOSIT,
                MPI_COMM_WORLD
            );
        }


        // Снятие средств
        else
        {
            cout
                << "[CLIENT "
                << rank
                << "] Withdrawal request: "
                << amount
                << endl;


            MPI_Send(
                &amount,
                1,
                MPI_DOUBLE,
                0,
                TAG_WITHDRAW,
                MPI_COMM_WORLD
            );
        }


        // Ожидание ответа банка
        double response[2];


        MPI_Recv(
            response,
            2,
            MPI_DOUBLE,
            0,
            TAG_RESPONSE,
            MPI_COMM_WORLD,
            MPI_STATUS_IGNORE
        );


        int result =
            static_cast<int>(
                response[0]
                );


        // Банк сообщил о банкротстве
        if (
            result
            == RESPONSE_BANKRUPT
            )
        {
            cout
                << "[CLIENT "
                << rank
                << "] Operation cancelled: BANKRUPTCY."
                << endl;


            bank_is_bankrupt = true;

            break;
        }


        // Небольшая задержка между операциями
        this_thread::sleep_for(
            chrono::milliseconds(80)
        );
    }


    // При обычном завершении отправляется сообщение TAG_DONE.
    //
    // При банкротстве банк уже завершает общий процесс,
    // поэтому дополнительное сообщение не требуется.
    if (!bank_is_bankrupt)
    {
        MPI_Send(
            nullptr,
            0,
            MPI_BYTE,
            0,
            TAG_DONE,
            MPI_COMM_WORLD
        );
    }
}


int main(
    int argc,
    char* argv[])
{
    // Инициализация MPI
    MPI_Init(
        &argc,
        &argv
    );


    int rank;
    int process_count;


    MPI_Comm_rank(
        MPI_COMM_WORLD,
        &rank
    );


    MPI_Comm_size(
        MPI_COMM_WORLD,
        &process_count
    );


    // Для демонстрации используется:
    //
    // процесс 0 — банк;
    // процессы 1, 2, 3 — клиенты.
    if (process_count < 4)
    {
        if (rank == 0)
        {
            cerr
                << "At least 4 MPI processes are required:"
                << endl;

            cerr
                << "1 bank + at least 3 clients."
                << endl;
        }


        MPI_Finalize();

        return 1;
    }


    // Первый аргумент:
    //
    // 1 — FCFS;
    // 2 — без FCFS.
    int mode = 1;


    if (argc >= 2)
    {
        mode =
            stoi(argv[1]);
    }


    // Второй аргумент:
    //
    // 0 — нормальный сценарий;
    // 1 — сценарий банкротства.
    int scenario = 0;


    if (argc >= 3)
    {
        scenario =
            stoi(argv[2]);
    }


    if (
        mode != 1
        && mode != 2
        )
    {
        if (rank == 0)
        {
            cerr
                << "Mode must be 1 or 2."
                << endl;
        }


        MPI_Finalize();

        return 1;
    }


    if (
        scenario != 0
        && scenario != 1
        )
    {
        if (rank == 0)
        {
            cerr
                << "Scenario must be 0 or 1."
                << endl;
        }


        MPI_Finalize();

        return 1;
    }


    MPI_Barrier(
        MPI_COMM_WORLD
    );


    // Процесс 0 — банк
    if (rank == 0)
    {
        runBank(
            process_count,
            mode,
            scenario
        );
    }


    // Остальные процессы — клиенты
    else
    {
        runClient(
            rank,
            scenario
        );
    }


    MPI_Finalize();


    return 0;
}