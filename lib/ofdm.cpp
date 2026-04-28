#include "ofdm.h"

#include <cmath>

#include <fftw3.h>

ofdm_params_t init_ofdm_params()
{
    ofdm_params_t p;
    p.fft_size = 128;
    p.cp_len = p.fft_size / 4;

    for (int i = 0; i < p.fft_size; i++)
    {
        if (i < 6 || i >= p.fft_size - 6) {
            continue;
        }
        if (i % 16 == 0) {
            p.pilot_carriers.push_back(i);
        } else {
            p.data_carriers.push_back(i);
        }
    }

    return p;
}

std::vector<std::complex<double>> fft(const std::vector<std::complex<double>>& in)
{
    const int n = static_cast<int>(in.size());
    std::vector<std::complex<double>> out(n);
    if (n == 0) {
        return out;
    }

    fftw_complex *fftw_in = static_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * n));
    fftw_complex *fftw_out = static_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * n));

    for (int i = 0; i < n; i++)
    {
        fftw_in[i][0] = in[i].real();
        fftw_in[i][1] = in[i].imag();
    }

    fftw_plan p = fftw_plan_dft_1d(n, fftw_in, fftw_out, FFTW_FORWARD, FFTW_ESTIMATE);
    fftw_execute(p);

    for (int i = 0; i < n; i++)
    {
        out[i] = std::complex<double>(fftw_out[i][0], fftw_out[i][1]);
    }

    fftw_destroy_plan(p);
    fftw_free(fftw_in);
    fftw_free(fftw_out);

    return out;
}

std::vector<std::complex<double>> ifft(const std::vector<std::complex<double>>& in)
{
    const int n = static_cast<int>(in.size());
    std::vector<std::complex<double>> out(n);
    if (n == 0) {
        return out;
    }

    fftw_complex *fftw_in = static_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * n));
    fftw_complex *fftw_out = static_cast<fftw_complex*>(fftw_malloc(sizeof(fftw_complex) * n));

    for (int i = 0; i < n; i++)
    {
        fftw_in[i][0] = in[i].real();
        fftw_in[i][1] = in[i].imag();
    }

    fftw_plan p = fftw_plan_dft_1d(n, fftw_in, fftw_out, FFTW_BACKWARD, FFTW_ESTIMATE);
    fftw_execute(p);

    for (int i = 0; i < n; i++)
    {
        out[i] = std::complex<double>(fftw_out[i][0] / n, fftw_out[i][1] / n);
    }

    fftw_destroy_plan(p);
    fftw_free(fftw_in);
    fftw_free(fftw_out);

    return out;
}

static ofdm_params_t make_legacy_params(const int nc)
{
    ofdm_params_t p;
    if (nc <= 0) {
        return p;
    }

    p.fft_size = nc;
    p.cp_len = nc / 8;
    p.data_carriers.reserve(nc);
    for (int i = 0; i < nc; i++) {
        p.data_carriers.push_back(i);
    }
    return p;
}

std::vector<std::complex<double>> ofdm_modulate(
    const std::vector<std::complex<double>>& data,
    const ofdm_params_t& params
)
{
    std::vector<std::complex<double>> tx;
    if (params.fft_size <= 0 || params.cp_len < 0 || params.data_carriers.empty()) {
        return tx;
    }

    int idx = 0;
    while (idx < static_cast<int>(data.size()))
    {
        std::vector<std::complex<double>> freq(params.fft_size, {0.0, 0.0});

        for (int i = 0; i < static_cast<int>(params.data_carriers.size()); i++)
        {
            if (idx >= static_cast<int>(data.size())) {
                break;
            }
            freq[params.data_carriers[i]] = data[idx++];
        }

        for (int i = 0; i < static_cast<int>(params.pilot_carriers.size()); i++)
        {
            freq[params.pilot_carriers[i]] = std::complex<double>(1.0, 0.0);
        }

        const std::vector<std::complex<double>> time = ifft(freq);

        for (int i = params.fft_size - params.cp_len; i < params.fft_size; i++)
        {
            tx.push_back(time[i]);
        }

        for (int i = 0; i < params.fft_size; i++)
        {
            tx.push_back(time[i]);
        }
    }

    return tx;
}

std::vector<std::complex<double>> ofdm_demodulate(
    const std::vector<std::complex<double>>& rx_samples,
    const ofdm_params_t& params
)
{
    std::vector<std::complex<double>> out;
    if (params.fft_size <= 0 || params.cp_len < 0 || params.data_carriers.empty()) {
        return out;
    }

    const int sym_len = params.fft_size + params.cp_len;
    int idx = 0;

    while (idx + sym_len <= static_cast<int>(rx_samples.size()))
    {
        std::vector<std::complex<double>> symbol(params.fft_size);

        for (int i = 0; i < params.fft_size; i++)
        {
            symbol[i] = rx_samples[idx + params.cp_len + i];
        }

        idx += sym_len;

        const std::vector<std::complex<double>> freq = fft(symbol);

        for (int i = 0; i < static_cast<int>(params.data_carriers.size()); i++)
        {
            out.push_back(freq[params.data_carriers[i]]);
        }
    }

    return out;
}

std::vector<std::complex<double>> ofdm_modulate(
    const std::vector<std::complex<double>>& symbols,
    int nc
)
{
    return ofdm_modulate(symbols, make_legacy_params(nc));
}

std::vector<std::complex<double>> ofdm_demodulate(
    const std::vector<std::complex<double>>& rx_signal,
    int nc
)
{
    return ofdm_demodulate(rx_signal, make_legacy_params(nc));
}

int ofdm_cp_sync(
    const std::vector<std::complex<double>>& rx_signal,
    int nc,
    int cp_len,
    std::vector<double>& metric
)
{
    metric.clear();

    const int symbol_len = nc + cp_len;
    if (nc <= 0 || cp_len <= 0 || static_cast<int>(rx_signal.size()) < symbol_len + nc) {
        return 0;
    }

    int best_index = 0;
    double best_value = -1.0;

    const int max_shift = static_cast<int>(rx_signal.size()) - symbol_len;
    metric.resize(max_shift, 0.0);

    for (int d = 0; d < max_shift; d++)
    {
        std::complex<double> corr = 0.0;
        double power = 0.0;

        for (int k = 0; k < cp_len; k++)
        {
            const std::complex<double> a = rx_signal[d + k];
            const std::complex<double> b = rx_signal[d + nc + k];
            corr += std::conj(a) * b;
            power += std::norm(b);
        }

        double value = 0.0;
        if (power > 1e-12) {
            value = std::abs(corr) / power;
        }

        metric[d] = value;

        if (value > best_value)
        {
            best_value = value;
            best_index = d;
        }
    }

    return best_index;
}
