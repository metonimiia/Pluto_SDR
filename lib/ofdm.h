#pragma once

#include <complex>
#include <vector>

struct ofdm_params_t {
    int fft_size = 0;
    int cp_len = 0;
    std::vector<int> data_carriers;
    std::vector<int> pilot_carriers;
};

ofdm_params_t init_ofdm_params();

std::vector<std::complex<double>> fft(const std::vector<std::complex<double>>& in);
std::vector<std::complex<double>> ifft(const std::vector<std::complex<double>>& in);

std::vector<std::complex<double>> ofdm_modulate(
    const std::vector<std::complex<double>>& data,
    const ofdm_params_t& params
);

std::vector<std::complex<double>> ofdm_demodulate(
    const std::vector<std::complex<double>>& rx_samples,
    const ofdm_params_t& params
);

// Legacy API, kept for backward compatibility with existing code.
std::vector<std::complex<double>> ofdm_modulate(
    const std::vector<std::complex<double>>& symbols,
    int Nc
);

std::vector<std::complex<double>> ofdm_demodulate(
    const std::vector<std::complex<double>>& rx_signal,
    int Nc
);

int ofdm_cp_sync(
    const std::vector<std::complex<double>>& rx_signal,
    int Nc,
    int cp_len,
    std::vector<double>& metric
);
