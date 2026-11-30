//
// Created by Joshua Fulton on 11/27/26.
//

#include "common.h"
#include <mpi.h>
#include <stdio.h>
#include <iostream>
#include <iomanip>
#include <vector>
#include <cstdint>

//dummy value for requesting work from rank 0
int zero = 0;

//dummy value for telling worker processes to stop
int stopPlease[2] = {10000, 18903285};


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


void fillArray_mpi(vector<int>& data, const Config& cfg) {
    int rank;
    int commSize;
    int dataSize = data.size();

    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &commSize);

    vector<int> pData(dataSize, 0);

    if (cfg.schedule == "STATIC") {
        int slice = dataSize / commSize;
        int remainder = dataSize % commSize;
        int start = rank * slice + min(rank, remainder);
        int end = start + slice + (rank < remainder ? 1 : 0);
        for (int i = start; i < end; ++i) {
            data[i] = formula(i);
            pData[i] = data[i];

        }
    }
    if (cfg.schedule == "CYCLIC") {
        int numOfChunks = (dataSize + cfg.chunk - 1) / cfg.chunk;
        for (int i = rank; i < numOfChunks; i += commSize) {
            int start = i * cfg.chunk;
            int end = (start + cfg.chunk) < dataSize ? start + cfg.chunk : dataSize;
            for (int j = start; j < end; ++j) {
                data[j] = formula(j);
                pData[j] = data[j];

            }
        }
    }
    if (cfg.schedule == "DYNAMIC") {
        if (rank == 0) {
            int next = 0;
            int idleWorkers = 0;
            int workerCount = commSize - 1;
            while (idleWorkers < workerCount) {

                MPI_Status status;
                MPI_Recv(&zero, 1, MPI_INT, MPI_ANY_SOURCE,wantWork, MPI_COMM_WORLD,&status);
                int src = status.MPI_SOURCE;
                if (next < dataSize) {
                    int slice[2];
                    slice[0] = next;
                    slice[1] = next + cfg.chunk < dataSize ? next + cfg.chunk : dataSize;
                    next = slice[1];
                    MPI_Send(slice, 2, MPI_INT, src, hereIsWork, MPI_COMM_WORLD);
                } else {
                    MPI_Send(stopPlease, 2, MPI_INT, src, stop, MPI_COMM_WORLD);
                    ++idleWorkers;
                }
            }
        } else {
            bool work = true;
            while (work) {
                MPI_Send(&zero, 1, MPI_INT, 0, wantWork, MPI_COMM_WORLD);

                int slice[2];
                MPI_Status status;
                MPI_Recv(slice, 2, MPI_INT, 0, MPI_ANY_TAG, MPI_COMM_WORLD, &status);
                if (status.MPI_TAG == stop) {
                    work = false;
                } else {
                    for (int i = slice[0]; i < slice[1]; ++i) {
                        data[i] = formula(i);
                        pData[i] = data[i];

                    }
                }
            }
        }
    }
    if (dataSize > 0) {
        MPI_Allreduce(pData.data(), data.data(), dataSize, MPI_INT, MPI_SUM, MPI_COMM_WORLD);
    }
}
double dot_product_mpi(const std::vector<double>& v1,
    const std::vector<double>& v2,
    const Config& cfg) {

    double local = 0.0;
    int rank = 0;
    int commSize = 1;

    int dataSize = v1.size();

    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &commSize);

    cout << rank << " " << commSize << endl;
    if (cfg.schedule == "STATIC") {
        int slice = dataSize / commSize;
        int remainder = dataSize % commSize;

        int start = rank * slice + min(rank, remainder);
        int end = start+ slice;
        if (rank < remainder) ++end;

        for (int i = start; i < end; ++i) {
            local += v1.at(i) * v2.at(i);
        }
    }

    if (cfg.schedule == "CYCLIC") {
        int numOfChunks = (dataSize + cfg.chunk - 1) / cfg.chunk;
        for (int i = rank; i < numOfChunks; i += commSize) {
            int start = i * cfg.chunk;
            int end = (start + cfg.chunk) < dataSize ? start + cfg.chunk : dataSize;
            for (int j = start; j < end; ++j) {
                local += v1.at(j) * v2.at(j);
            }
        }
    }

    if (cfg.schedule == "DYNAMIC") {

        if (rank == 0) {
            int next = 0;
            int idleWorkers = 0;
            int workerCount = commSize - 1;
            double partial = 0.0;

            while (idleWorkers < workerCount) {
                double workerPart = 0.0;
                MPI_Status status;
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
                    MPI_Send(slice, 2, MPI_INT, src, hereIsWork, MPI_COMM_WORLD);
                } else {
                    MPI_Send(stopPlease, 2, MPI_INT, src, stop, MPI_COMM_WORLD);
                    ++idleWorkers;
                }
            }
            local = partial;
        } else {
            double partialSend = 0.0;
            bool work = true;
            while (work) {
                MPI_Send(&partialSend, 1, MPI_DOUBLE, 0, wantWork, MPI_COMM_WORLD);
                partialSend = 0.0;
                int slice[2] = {0, 0};
                MPI_Status status;
                MPI_Recv(slice, 2, MPI_INT, 0, MPI_ANY_TAG, MPI_COMM_WORLD, &status);

                if (status.MPI_TAG == stop) {
                    work = false;
                } else {
                    for (int i = slice[0]; i < slice[1]; ++i) {
                        partialSend += v1.at(i) * v2.at(i);
                    }
                }
            }
        }
    }
    double global = 0.0;
    MPI_Allreduce(&local, &global, 1, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
    return global;
}


long long monte_carlo_mpi(const vector<double>& x, const vector<double>& y, const Config& cfg) {

    int rank;
    int commSize;
    int dataSize = x.size();

    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &commSize);

    long long localCount = 0;
    long long globalCount = 0.00;


    if (cfg.schedule == "STATIC") {
        int slice = dataSize / commSize;
        int remainder = dataSize % commSize;
        int start = rank * slice + min(rank, remainder);
        int end = start + slice + (rank < remainder ? 1 : 0);
        for (int i = start; i < end; ++i) {
            if (x[i] * x[i] + y[i] * y[i] <= 1.0) ++localCount;
        }

    }
    if (cfg.schedule == "CYCLIC") {
        int numOfChunks = (dataSize + cfg.chunk - 1) / cfg.chunk;
        for (int i = rank; i < numOfChunks; i += commSize) {
            int start = i * cfg.chunk;
            int end = (start + cfg.chunk) < dataSize ? start + cfg.chunk : dataSize;
            for (int j = start; j < end; ++j) {
                if (x[j] * x[j] + y[j] * y[j] <= 1.0) ++localCount;
            }
        }
    }

    if (cfg.schedule == "DYNAMIC") {
        if (rank == 0) {
            int next = 0;
            int idleWorkers = 0;
            int workerCount = commSize - 1;

            while (idleWorkers < workerCount) {
                MPI_Status status;
                MPI_Recv(&zero, 1, MPI_INT, MPI_ANY_SOURCE, wantWork, MPI_COMM_WORLD, &status);

                int src = status.MPI_SOURCE;
                if (next < dataSize) {
                    int slice[2];
                    slice[0] = next;
                    slice[1] = next + cfg.chunk < dataSize ? next + cfg.chunk : dataSize;
                    next = slice[1];

                    MPI_Send(slice, 2, MPI_INT, src, hereIsWork, MPI_COMM_WORLD);
                } else {
                    MPI_Send(stopPlease, 2, MPI_INT, src, stop, MPI_COMM_WORLD);
                    ++idleWorkers;
                }
            }
        } else {
            bool work = true;
            while (work) {
                MPI_Send(&zero, 1, MPI_INT, 0, wantWork, MPI_COMM_WORLD);
                int slice[2] = {0, 0};
                MPI_Status status;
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

    MPI_Allreduce(&localCount, &globalCount, 1, MPI_LONG_LONG, MPI_SUM, MPI_COMM_WORLD);
    return globalCount;

}