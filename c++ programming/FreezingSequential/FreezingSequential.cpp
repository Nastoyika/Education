#include <iostream>
#include <vector>
#include <cmath>
#include <chrono>
#include <iomanip>
#include <algorithm>

// Physical parameters
constexpr double L = 0.01;

constexpr double T_COLD = -10.0;
constexpr double T_WATER = 10.0;

constexpr double A_ICE = 8.2e-6;
constexpr double A_WATER = 1.0e-6;

constexpr double LAMBDA_ICE = 15.5;
constexpr double LAMBDA_WATER = 4.19;

constexpr double LATENT_HEAT = 3.3e5;
constexpr double DENSITY = 1000.0;

// Time step
constexpr double TAU = 0.01;

// Maximum number of time steps
constexpr int MAX_STEPS = 2000000;

// Choose the spatial step using the stability conditions
int chooseSegments() {
    for (int segments = 1000; segments >= 2; --segments) {
        double q = L / segments;

        double rIce = A_ICE * TAU / (q * q);
        double rWater = A_WATER * TAU / (q * q);

        if (rIce < 0.5 && rWater < 0.5) {
            return segments;
        }
    }

    return -1;
}

// Calculate temperature at one internal grid point
double calculateTemperature(
    const std::vector<double>& T,
    int i,
    int frontIndex,
    double rIce,
    double rWater
) {
    // Temperature at the phase boundary is zero
    if (i == frontIndex) {
        return 0.0;
    }

    // Select the thermal diffusivity coefficient
    double r = (i < frontIndex) ? rIce : rWater;

    // Explicit finite-difference heat equation
    return T[i] + r * (
        T[i - 1] - 2.0 * T[i] + T[i + 1]
        );
}

int main() {
    // 1. Automatic grid selection
    int segments = chooseSegments();

    if (segments < 0) {
        std::cerr << "No stable grid found!\n";
        return 1;
    }

    double q = L / segments;
    int N = segments + 1;

    double rIce = A_ICE * TAU / (q * q);
    double rWater = A_WATER * TAU / (q * q);

    double frontFactor =
        TAU / (LATENT_HEAT * DENSITY * q);

    std::cout << std::fixed << std::setprecision(9);

    std::cout << "=== SEQUENTIAL CALCULATION ===\n";
    std::cout << "Grid points: " << N << "\n";
    std::cout << "q = " << q << " m\n";
    std::cout << "tau = " << TAU << " s\n";
    std::cout << "rIce = " << rIce << "\n";
    std::cout << "rWater = " << rWater << "\n\n";

    // 2. Initial temperature distribution
    std::vector<double> T(N, T_WATER);
    std::vector<double> Tnew(N, T_WATER);

    // Cold left boundary
    T[0] = T_COLD;

    // Numerical initialization of the ice layer
    double xi = q;
    T[1] = 0.0;

    double time = 0.0;
    int steps = 0;
    bool finished = false;

    auto start = std::chrono::steady_clock::now();

    // 3. Main simulation
    while (steps < MAX_STEPS) {

        // Grid node nearest to the moving boundary
        int frontIndex = static_cast<int>(
            std::floor(xi / q + 0.5)
            );

        frontIndex = std::clamp(frontIndex, 1, N - 2);

        // 4. Calculate movement of the ice front
        double xiNew = xi - frontFactor * (
            LAMBDA_ICE * T[frontIndex - 1] +
            LAMBDA_WATER * T[frontIndex + 1]
            );

        if (!std::isfinite(xiNew)) {
            std::cerr << "Numerical error!\n";
            return 1;
        }

        steps++;

        // 5. Check whether all water has frozen
        if (xiNew >= L) {
            // Interpolate the time of reaching x = L
            double fraction = (L - xi) / (xiNew - xi);
            time += TAU * fraction;

            xi = L;
            finished = true;
            break;
        }

        // 6. Left boundary condition
        Tnew[0] = T_COLD;

        // 7. Update internal temperatures
        for (int i = 1; i < N - 1; ++i) {
            Tnew[i] = calculateTemperature(
                T, i, frontIndex, rIce, rWater
            );
        }

        // 8. Right insulated boundary
        Tnew[N - 1] = Tnew[N - 2];

        // 9. Move to the next time layer
        T.swap(Tnew);
        xi = xiNew;
        time += TAU;
    }

    auto finish = std::chrono::steady_clock::now();

    double elapsed =
        std::chrono::duration<double>(finish - start).count();

    // 10. Output
    if (finished) {
        std::cout << "Freezing completed!\n";
        std::cout << "Freezing time = " << time << " s\n";
    }
    else {
        std::cout << "Calculation stopped at step limit.\n";
        std::cout << "Current front = " << xi << " m\n";
    }

    std::cout << "Steps = " << steps << "\n";
    std::cout << "Execution time = " << elapsed << " s\n";

    return finished ? 0 : 1;
}
