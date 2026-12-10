//authors: josh fulton, adam deslatte, mason baxter, carter lewis
#include "common.h"
#include <mpi.h>
#include <stdio.h>
#include <iostream>
#include <iomanip>
#include <vector>
#include <cstdint>
#include <algorithm>

//dummy value for requesting work from rank 0
int zero = 0;

//dummy value for telling worker processes to stop
int stopPlease[2] = {10000, 18903285};

/***************************
 * description: helper function to help with fill array logic
 * return: integer using loop formula
 * precondition: none
 * postcondition: value is generated using loop formula
 ***************************/

int formula(int x) {
    uint64_t r = x % M;
    return static_cast<int>((r * r % M + 3 * r % M + 7) % M);
}
//tags for processes to keep track of status
enum tags {
    wantWork = 1,
    hereIsWork = 2,
    stop = 3
};

static void traceRange(int rank, int start, int end) {
    if (tracing && start < end) printf("TRACE: ASSIGN rank %d range [%d, %d]\n", rank, start, end - 1);
}



/***************************
 * description: fills an array using MPI processes with parameters from config
 * return: none
 * precondition: MPI has been initialized and config contains parameters
 * postcondition: final array contains the values worked by each process
 ***************************/
void fillArray_mpi(vector<int>& data, const Config& cfg) {

    //identifies the local process
    int rank;
    //identifies number of processes
    int commSize;
    //identifies size of data
    int dataSize = data.size();

    //retrieves local rank and size of communicator
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &commSize);
    //vector to hold partial data in each process
    vector<int> pData(dataSize, 0);

    //takes slices of the data and distributes them
    if (cfg.schedule == "STATIC") {
        int slice = dataSize / commSize;
        int remainder = dataSize % commSize;

        //if there is a remainder, ranks that are less than remainder get extra
        int start = rank * slice + min(rank, remainder);
        int end = start + slice + (rank < remainder ? 1 : 0);
        traceRange(rank, start, end);
        for (int i = start; i < end; ++i) {
            pData[i] = formula(i);

        }
    }

    //Chunks are given round-robin style
    if (cfg.schedule == "CYCLIC") {
        const long long numOfChunks =
            dataSize / cfg.chunk + (dataSize % cfg.chunk != 0);

        for (long long i = rank; i < numOfChunks; i += commSize) {
            const int start = static_cast<int>(i * cfg.chunk);
            const int end = start + static_cast<int>(
                min<long long>(cfg.chunk, dataSize - start));
            traceRange(rank, start, end);
            for (int j = start; j < end; ++j) {
                pData[j] = formula(j);

            }
        }
    }
    if (cfg.schedule == "DYNAMIC") {
        //checks if it is root rank
        if (rank == 0) {
            int next = 0;
            int idleWorkers = 0;
            int workerCount = commSize - 1;
            while (idleWorkers < workerCount) {
                MPI_Status status;
                //receives messages from all other processes that want work
                MPI_Recv(&zero, 1, MPI_INT, MPI_ANY_SOURCE,wantWork, MPI_COMM_WORLD,&status);
                // holds the rank from which message was received
                int src = status.MPI_SOURCE;
                if (next < dataSize) {
                    //holds where in data work ranges from
                    int slice[2];
                    slice[0] = next;
                    slice[1] = next + cfg.chunk < dataSize ? next + cfg.chunk : dataSize;
                    next = slice[1];
                    traceRange(src, slice[0], slice[1]);
                    //sends process the work
                    MPI_Send(slice, 2, MPI_INT, src, hereIsWork, MPI_COMM_WORLD);
                } else {
                    //tells process there is no more work
                    MPI_Send(stopPlease, 2, MPI_INT, src, stop, MPI_COMM_WORLD);
                    ++idleWorkers;
                }
            }
        } else {
            bool work = true;
            while (work) {
                //requests work from head rank
                MPI_Send(&zero, 1, MPI_INT, 0, wantWork, MPI_COMM_WORLD);

                int slice[2];
                MPI_Status status;
                //receives work from head rank
                MPI_Recv(slice, 2, MPI_INT, 0, MPI_ANY_TAG, MPI_COMM_WORLD, &status);
                //stops working when told
                if (status.MPI_TAG == stop) {
                    work = false;
                } else {
                    for (int i = slice[0]; i < slice[1]; ++i) {
                        pData[i] = formula(i);

                    }
                }
            }
        }
    }
    if (dataSize > 0) {
        //combines the data from every process
        MPI_Allreduce(pData.data(), data.data(), dataSize, MPI_INT, MPI_SUM, MPI_COMM_WORLD);
    }
}



/*********************
 * description: determins dot products of two vectors and sums results
 * return: double (the dot product sum)
 * precondition: MPI has been initialized and config has parameters
 * postcondition: returns the dot product 
 */
double dot_product_mpi(const std::vector<double>& v1,
    const std::vector<double>& v2,
    const Config& cfg) {

    //local ranks contribution
    double local = 0.0;
    //holds value of the rank
    int rank = 0;
    //holds value of number of processes
    int commSize = 1;
    int dataSize = v1.size();

    //retrieves local rank and num of processes
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &commSize);

    if (cfg.schedule == "STATIC") {
        //slice for each process
        int slice = dataSize / commSize;
        //what is left over
        int remainder = dataSize % commSize;

        //determines where in data to start
        int start = rank * slice + min(rank, remainder);
        int end = start + slice;
        if (rank < remainder) ++end;
        traceRange(rank, start, end);

        for (int i = start; i < end; ++i) {
            local += v1.at(i) * v2.at(i);
        }
    }

    //gives each process chunk of data and assigns them round robin
    if (cfg.schedule == "CYCLIC") {
        const long long numOfChunks =
            dataSize / cfg.chunk + (dataSize % cfg.chunk != 0);

        for (long long i = rank; i < numOfChunks; i += commSize) {
            const int start = static_cast<int>(i * cfg.chunk);
            const int end = start + static_cast<int>(
                min<long long>(cfg.chunk, dataSize - start));
            traceRange(rank, start, end);
            for (int j = start; j < end; ++j) {
                local += v1.at(j) * v2.at(j);
            }
        }
    }

    //workers compute partial sums and is reduced into one final sum
    if (cfg.schedule == "DYNAMIC") {
        //checks to see if rank is root rank
        if (rank == 0) {
            int next = 0;
            int idleWorkers = 0;
            int workerCount = commSize - 1;
            double partial = 0.0;

            while (idleWorkers < workerCount) {
                double workerPart = 0.0;
                MPI_Status status;
                //request for work and/or data calculated form worker
                MPI_Recv(&workerPart, 1,
                    MPI_DOUBLE, MPI_ANY_SOURCE,
                    MPI_ANY_TAG, MPI_COMM_WORLD, &status);

                partial += workerPart;
                int src = status.MPI_SOURCE;
                if (next < dataSize) {
                    int slice[2];
                    slice[0] = next;
                    slice[1] = next + cfg.chunk < dataSize ? next + cfg.chunk : dataSize;
                    next = slice[1];
                    traceRange(src, slice[0], slice[1]);
                    //sends work to process who requested
                    MPI_Send(slice, 2, MPI_INT, src, hereIsWork, MPI_COMM_WORLD);
                } else {
                    //tells process there is no more work
                    MPI_Send(stopPlease, 2, MPI_INT, src, stop, MPI_COMM_WORLD);
                    ++idleWorkers;
                }
            }
            local = partial;
        } else {
            double partialSend = 0.0;
            bool work = true;
            while (work) {
                //ranks other than root request work from root rank
                MPI_Send(&partialSend, 1, MPI_DOUBLE, 0, wantWork, MPI_COMM_WORLD);
                partialSend = 0.0;
                int slice[2] = {0, 0};
                MPI_Status status;
                //ranks receive work from root process
                MPI_Recv(slice, 2, MPI_INT, 0, MPI_ANY_TAG, MPI_COMM_WORLD, &status);

                if (status.MPI_TAG == stop) {
                    work = false;
                } else {
                    for (int i = slice[0]; i < slice[1]; ++i) {
                        partialSend += v1.at(i) * v2.at(i);
                    }
                    if (tracing) printf("TRACE: PARTIAL rank %d value %.12g\n", rank, partialSend);
                }
            }
        }
    }
    double global = 0.0;
    if (tracing && cfg.schedule != "DYNAMIC") printf("TRACE: PARTIAL rank %d value %.12g\n", rank, local);
    //reduced into final dot product sum
    MPI_Allreduce(&local, &global, 1, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
    return global;
}


/***********************
 * description: counts inner circle points using MPI processes
 * return: long long (total count of inside circle points)
 * precondition: MPI is initialized and config has correct parameters
 * postcondition: returns global count using local counts from processes
 */

long long monte_carlo_mpi(const vector<double>& x, const vector<double>& y, const Config& cfg) {

    int rank;
    int commSize;
    int dataSize = x.size();

    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &commSize);

    //holds the local count for each process
    long long localCount = 0;
    long long globalCount = 0.00;


    //block of data assigned for each rank
    if (cfg.schedule == "STATIC") {
        int slice = dataSize / commSize;
        int remainder = dataSize % commSize;
        int start = rank * slice + min(rank, remainder);
        int end = start + slice + (rank < remainder ? 1 : 0);
        traceRange(rank, start, end);
        for (int i = start; i < end; ++i) {
            if (x[i] * x[i] + y[i] * y[i] <= 1.0) ++localCount;
        }

    }

    //chunks assigned round robin style
    if (cfg.schedule == "CYCLIC") {
        const long long numOfChunks =
            dataSize / cfg.chunk + (dataSize % cfg.chunk != 0);

        for (long long i = rank; i < numOfChunks; i += commSize) {
            const int start = static_cast<int>(i * cfg.chunk);
            const int end = start + static_cast<int>(
                min<long long>(cfg.chunk, dataSize - start));
            traceRange(rank, start, end);
            for (int j = start; j < end; ++j) {
                if (x[j] * x[j] + y[j] * y[j] <= 1.0) ++localCount;
            }
        }
    }

    //root rank disperses work
    if (cfg.schedule == "DYNAMIC") {
        if (rank == 0) {
            int next = 0;
            int idleWorkers = 0;
            //rank 0 is not a worker
            int workerCount = commSize - 1;

            while (idleWorkers < workerCount) {
                MPI_Status status;
                //receives work request from processes other than root
                MPI_Recv(&zero, 1, MPI_INT, MPI_ANY_SOURCE, wantWork, MPI_COMM_WORLD, &status);

                int src = status.MPI_SOURCE;
                if (next < dataSize) {
                    int slice[2];
                    slice[0] = next;
                    slice[1] = next + cfg.chunk < dataSize ? next + cfg.chunk : dataSize;
                    next = slice[1];
                    traceRange(src, slice[0], slice[1]);

                    //assigns work to the source of request
                    MPI_Send(slice, 2, MPI_INT, src, hereIsWork, MPI_COMM_WORLD);
                } else {
                    //tells worker to stop
                    MPI_Send(stopPlease, 2, MPI_INT, src, stop, MPI_COMM_WORLD);
                    ++idleWorkers;
                }
            }
        } else {
            bool work = true;
            while (work) {
                //sends request to root rank
                MPI_Send(&zero, 1, MPI_INT, 0, wantWork, MPI_COMM_WORLD);
                int slice[2] = {0, 0};
                MPI_Status status;
                //receives work from root rank
                MPI_Recv(slice, 2, MPI_INT, 0, MPI_ANY_TAG, MPI_COMM_WORLD, &status);

                if (status.MPI_TAG == stop) {
                    work = false;
                } else {
                    for (int i = slice[0]; i < slice[1]; ++i) {
                        if (x[i] * x[i] + y[i] * y[i] <= 1.0) ++localCount;
                    }
                }
            }
        }
    }

    if (tracing) printf("TRACE: PARTIAL rank %d value %lld\n", rank, localCount);
    //reduces counts from all ranks into global count
    MPI_Allreduce(&localCount, &globalCount, 1, MPI_LONG_LONG, MPI_SUM, MPI_COMM_WORLD);
    return globalCount;

}
