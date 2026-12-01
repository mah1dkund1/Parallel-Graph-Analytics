// Every shared-memory backend. Programs that use MPI also include mpi.hpp, before
// the algorithm headers or after them: operators are found by argument type.
#pragma once

#include "pga/backends/async.hpp"
#include "pga/backends/mutex.hpp"
#include "pga/backends/omp.hpp"
#include "pga/backends/seq.hpp"
#include "pga/backends/simd.hpp"
