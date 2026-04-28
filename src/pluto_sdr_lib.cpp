#include <fftw3.h>
#include <stdio.h> //printf
#include <stdlib.h> //free
#include <stdint.h>
#include <complex>
#include <vector>
#include <iostream> 
#include <cstdint>
#include <numeric>
#include <algorithm>
#include <cmath>

#include <SoapySDR/Device.h>
#include <SoapySDR/Formats.h>

#include "bit_generation.h"
#include "pulse_shaping.h"
#include "modulation.h"
#include "math_operations.h"
#include "freq_sync.h"
#include "time_sync.h"
#include "test_rx_samples_pam_qam4_2_barker13.h"
#include "test_rx_samples_bpsk_barker13.h"
#include "pluto_sdr_lib.h"
#include "ofdm.h"

struct SoapySDRDevice *setup_pluto_sdr(sdr_config_t *config)
{
    // Создание сущности устройства
    // args can be user defined or from the enumeration result
    SoapySDRKwargs args = {};
    char buffer_size[10]; // Allocate enough space
    sprintf(buffer_size, "%d", config->buffer_size);
    SoapySDRKwargs_set(&args, "driver", "plutosdr");
    if (1) {
        SoapySDRKwargs_set(&args, "uri", config->name);
    } else {
        SoapySDRKwargs_set(&args, "uri", "ip:192.168.2.1");
    }
    SoapySDRKwargs_set(&args, "direct", "1");
    SoapySDRKwargs_set(&args, "timestamp_every", buffer_size);
    SoapySDRKwargs_set(&args, "loopback", "0");
    SoapySDRDevice *sdr = SoapySDRDevice_make(&args);
    SoapySDRKwargs_clear(&args);

    if (sdr == NULL)
    {
        printf("SoapySDRDevice_make fail: %s\n", SoapySDRDevice_lastError());
        return NULL;
    }

    // Настраиваем устройства RX\TX
    if (SoapySDRDevice_setBandwidth(sdr, SOAPY_SDR_RX, 0, config->rx_bandwidth) != 0)
    {
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_RX, 0, config->rx_sample_rate) != 0)
    {
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_RX, 0, config->rx_carrier_freq, NULL) != 0)
    {
        printf("setFrequency rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setBandwidth(sdr, SOAPY_SDR_TX, 0, config->tx_bandwidth) != 0)
    {
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_TX, 0, config->tx_sample_rate) != 0)
    {
        printf("setSampleRate tx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_TX, 0, config->tx_carrier_freq, NULL) != 0)
    {
        printf("setFrequency tx fail: %s\n", SoapySDRDevice_lastError());
    }
    printf("SoapySDRDevice_getFrequency tx: %lf\n", SoapySDRDevice_getFrequency(sdr, SOAPY_SDR_TX, 0));

    return sdr;
}

struct SoapySDRStream *setup_stream(struct SoapySDRDevice *sdr, sdr_config_t *config, bool isRx)
{
    if(sdr){
        size_t channel_count = sizeof(config->channels) / sizeof(config->channels[0]);
        SoapySDRStream *stream;

        if(isRx){
            stream = SoapySDRDevice_setupStream(sdr, SOAPY_SDR_RX, SOAPY_SDR_CS16, config->channels, channel_count, NULL);
            if (stream == NULL)
            {
                printf("setupStream rx fail: %s\n", SoapySDRDevice_lastError());
                SoapySDRDevice_unmake(sdr);
                return NULL;
            }
            if(SoapySDRDevice_setGain(sdr, SOAPY_SDR_RX, *config->channels, config->rx_gain) !=0 ){
                printf("setGain rx fail: %s\n", SoapySDRDevice_lastError());
            }
            
            // Получение MTU (Maximum Transmission Unit), в нашем случае - размер буферов. 
            size_t rx_mtu = SoapySDRDevice_getStreamMTU(sdr, stream);
            printf("MTU - RX: %lu\n",rx_mtu);

            //activate streams
            SoapySDRDevice_activateStream(sdr, stream, 0, 0, 0); //start streaming
            
            printf("Streams are activated\n");
        } else {
            stream = SoapySDRDevice_setupStream(sdr, SOAPY_SDR_TX, SOAPY_SDR_CS16, config->channels, channel_count, NULL);
            if (stream == NULL)
            {
                printf("setupStream tx fail: %s\n", SoapySDRDevice_lastError());
                SoapySDRDevice_unmake(sdr);
                return NULL;
            }
            if(SoapySDRDevice_setGain(sdr, SOAPY_SDR_TX, *config->channels, config->tx_gain) !=0 ){
                printf("setGain tx fail: %s\n", SoapySDRDevice_lastError());
            }
            size_t tx_mtu = SoapySDRDevice_getStreamMTU(sdr, stream);
            printf("MTU - TX: %lu\n", tx_mtu);

            SoapySDRDevice_activateStream(sdr, stream, 0, 0, 0); //start streaming
        }
        return stream;
    } else {
        return NULL;
    }
}

void fill_test_tx_buffer(int16_t *buffer, int size)
{
    int Nsps = 10;
    std::vector<int> bit_array = generate_bit_array(size/Nsps*2);
    std::vector<std::complex<double>> modulated_array = modulate(bit_array, 2);
    std::vector<std::complex<double>> upsampled_bit_array = upsample(modulated_array, Nsps);
    std::vector<std::complex<double>> pulse_shaped = pulse_shaping(upsampled_bit_array, 0, Nsps);
    std::cout << "размер массива битов = " << bit_array.size() << std::endl;
    std::cout << "размер модулируемого массива = " << modulated_array.size() << std::endl;
    std::cout << "Размер после апсемплинга = " << upsampled_bit_array.size() << std::endl;
    std::cout << "Размер импульса = " << pulse_shaped.size() << std::endl;
    // заполнение tx_buff значениями сэмплов первые 16 бит - I, вторые 16 бит - Q.
    // for (int i = 0; i < pulse_shaped.size(); i++)
    // {
    //     std::cout << pulse_shaped[i] << " ";
    // }
    // std::cout << std::endl;
    for (int i = 0; i < 2 * size; i+=2)
    {
        buffer[i] = int(pulse_shaped[i].real() * 2000) << 4;
        buffer[i + 1] = int(pulse_shaped[i].imag() * 2000) << 4;
        //std::cout << buffer[i] << " " << buffer[i+1] << " ";
    }
    std::cout << std::endl;

    //prepare fixed bytes in transmit buffer
    //we transmit a pattern of FFFF FFFF [TS_0]00 [TS_1]00 [TS_2]00 [TS_3]00 [TS_4]00 [TS_5]00 [TS_6]00 [TS_7]00 FFFF FFFF
    //that is a flag (FFFF FFFF) followed by the 64 bit timestamp, split into 8 bytes and packed into the lsb of each of the DAC words.
    //DAC samples are left aligned 12-bits, so each byte is left shifted into place
    for(size_t i = 0; i < 2; i++)
    {
        buffer[0 + i] = 0xffff;
        // 8 x timestamp words
        buffer[10 + i] = 0xffff;
    }
}

static int find_ofdm_symbol_start(
    const std::vector<std::complex<double>> &samples,
    const ofdm_params_t &params,
    double &best_metric
)
{
    const int sym_len = params.fft_size + params.cp_len;
    if (params.fft_size <= 0 || params.cp_len <= 0 || static_cast<int>(samples.size()) < sym_len) {
        best_metric = 0.0;
        return 0;
    }

    best_metric = 0.0;
    int best_index = 0;

    for (int n = 0; n <= static_cast<int>(samples.size()) - sym_len; n++)
    {
        std::complex<double> corr = 0.0;
        double p1 = 0.0;
        double p2 = 0.0;

        for (int i = 0; i < params.cp_len; i++)
        {
            const std::complex<double> a = samples[n + i];
            const std::complex<double> b = samples[n + params.fft_size + i];
            corr += a * std::conj(b);
            p1 += std::norm(a);
            p2 += std::norm(b);
        }

        const double denom = std::sqrt(p1 * p2) + 1e-12;
        const double metric = std::abs(corr) / denom;
        if (metric > best_metric)
        {
            best_metric = metric;
            best_index = n;
        }
    }

    return best_index;
}

static void sync_legacy_ofdm_view(test_set_t &ofdm)
{
    ofdm.ofdm_params = ofdm.params;
    ofdm.ofdm_nc = ofdm.params.fft_size;
    ofdm.ofdm_cp = ofdm.params.cp_len;
    ofdm.ofdm_tx_symbols = ofdm.modulated_symbols;
    ofdm.ofdm_tx_time = ofdm.ofdm_tx_samples;
    ofdm.ofdm_rx_time = ofdm.ofdm_rx_samples;
    ofdm.ofdm_rx_symbols = ofdm.rx_data_symbols;
    ofdm.ofdm_carrier_map = ofdm.carrier_map;
    ofdm.ofdm_start_index = ofdm.detected_symbol_start;
    ofdm.ofdm_detected_symbols_in_buffer = ofdm.detected_symbols_in_buffer;
    ofdm.ofdm_detected_cp_metric = ofdm.detected_cp_metric;
}

void run_sdr(sdr_global_t *sdr)
{
    if (sdr->sdr)
    {
        const long timeoutUs = 400000;
        int buffers_read = 0;

        while (sdr->running)
        {
            void *rx_buffs[] = {sdr->phy.pluto_rx_buffer};
            int flags = 0;
            long long timeNs = 0;

            int sr = SoapySDRDevice_readStream(
                sdr->sdr,
                sdr->rxStream,
                rx_buffs,
                sdr->sdr_config.buffer_size,
                &flags,
                &timeNs,
                timeoutUs
            );

            if (sr < 0)
            {
                printf("ERROR. SoapySDRDevice_readStream.\n");
                continue;
            }
            
            if (!sdr->sdr_config.is_tx)
            {
                sdr->phy.raw_samples.resize(sr);
                for (int i = 0; i < sr; i++)
                {
                    sdr->phy.raw_samples[i] = std::complex<double>(
                        sdr->phy.pluto_rx_buffer[i * 2] / 2048.0,
                        sdr->phy.pluto_rx_buffer[i * 2 + 1] / 2048.0
                    );
                }

                if (sdr->use_ofdm)
                {
                    process_realtime_ofdm(sdr);
                }
                else
                {
                    const int nsps = sdr->phy.Nsps;
                    const int syms = 5;
                    const double beta = 0.75;
                    std::vector<double> filter = srrc(syms, beta, nsps, 0.0f);

                    sdr->phy.matched_samples = convolve(sdr->phy.raw_samples, filter);

                    if (!sdr->phy.matched_samples.empty())
                    {
                        sdr->phy.symb_sync_samples =
                            clock_recovery_mueller_muller(sdr->phy.matched_samples, nsps);
                    }
                    else
                    {
                        sdr->phy.symb_sync_samples.clear();
                    }

                    if (!sdr->phy.symb_sync_samples.empty())
                    {
                        sdr->phy.costas_sync_samples =
                            costas_loop_bpsk(sdr->phy.symb_sync_samples);
                    }
                    else
                    {
                        sdr->phy.costas_sync_samples.clear();
                    }
                }
            }

            sdr->phy.rx_timeNs = timeNs;

            long long tx_time = timeNs + (4 * 1000 * 1000);

            void *tx_buffs[] = {sdr->phy.pluto_tx_buffer};

            for (size_t i = 0; i < 8; i++)
            {
                uint8_t tx_time_byte = (tx_time >> (i * 8)) & 0xff;
                sdr->phy.pluto_tx_buffer[2 + i] = tx_time_byte << 4;
            }
            
            if (sdr->sdr_config.is_tx == true)
            {
                if ((buffers_read % 2) == 0)
                {
                    flags = SOAPY_SDR_HAS_TIME;
                    int st = SoapySDRDevice_writeStream(
                        sdr->sdr,
                        sdr->txStream,
                        (const void * const*)tx_buffs,
                        sdr->sdr_config.buffer_size,
                        &flags,
                        tx_time,
                        timeoutUs
                    );

                    if (st != sdr->sdr_config.buffer_size)
                    {
                        printf("TX Failed: %i\n", st);
                    }
                }
                buffers_read++;
            }
        }

        close_pluto_sdr(sdr);
    }
}

void prepare_test_tx_buffer_ofdm(sdr_global_t *sdr)
{
    test_set_t &ofdm = sdr->test_bpsk_ofdm;
    ofdm = test_set_t();
    ofdm.params = init_ofdm_params();

    std::vector<int> hello_sibguti = {
        0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0,
        0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0,
        0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1,
        0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0,
        0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0,
        0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0,
        0, 0, 1, 1, 0, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 0,
        1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 1, 1, 0,
        1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 0,
        1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0,
        0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1, 0,
        0, 0, 0, 1, 1, 0, 0, 0, 0
    };

    const int payload_bits = std::min(
        static_cast<int>(hello_sibguti.size()),
        static_cast<int>(ofdm.params.data_carriers.size())
    );
    ofdm.bit_array.assign(
        hello_sibguti.begin(),
        hello_sibguti.begin() + payload_bits
    );

    ofdm.modulated_symbols = modulate(ofdm.bit_array, 1);
    ofdm.ofdm_tx_samples = ofdm_modulate(ofdm.modulated_symbols, ofdm.params);

    ofdm.carrier_map.assign(ofdm.params.fft_size, 0.0);
    for (int i = 0; i < static_cast<int>(ofdm.params.data_carriers.size()); i++) {
        ofdm.carrier_map[ofdm.params.data_carriers[i]] = 1.0;
    }
    for (int i = 0; i < static_cast<int>(ofdm.params.pilot_carriers.size()); i++) {
        ofdm.carrier_map[ofdm.params.pilot_carriers[i]] = 2.0;
    }

    const int sym_len = ofdm.params.fft_size + ofdm.params.cp_len;
    if (static_cast<int>(ofdm.ofdm_tx_samples.size()) >= sym_len) {
        ofdm.ofdm_symbol_no_cp.resize(ofdm.params.fft_size);
        for (int i = 0; i < ofdm.params.fft_size; i++) {
            ofdm.ofdm_symbol_no_cp[i] = ofdm.ofdm_tx_samples[ofdm.params.cp_len + i];
        }
        ofdm.fft_symbol = fft(ofdm.ofdm_symbol_no_cp);
        ofdm.fft_magnitude.resize(ofdm.fft_symbol.size());
        for (int i = 0; i < static_cast<int>(ofdm.fft_symbol.size()); i++) {
            ofdm.fft_magnitude[i] = std::abs(ofdm.fft_symbol[i]);
        }
    }

    sync_legacy_ofdm_view(ofdm);

    if (ofdm.ofdm_tx_samples.empty()) {
        std::cout << "OFDM TX prepare failed: empty waveform" << std::endl;
        return;
    }

    int j = 0;
    const int tx_words = 2 * sdr->sdr_config.buffer_size;
    for (int i = 12; i + 1 < tx_words; i += 2)
    {
        const auto &sample =
            ofdm.ofdm_tx_samples[
                j % ofdm.ofdm_tx_samples.size()
            ];

        sdr->phy.pluto_tx_buffer[i]     = int(sample.real() * 2000.0) << 4;
        sdr->phy.pluto_tx_buffer[i + 1] = int(sample.imag() * 2000.0) << 4;
        j++;
    }

    for (size_t i = 0; i < 2; i++)
    {
        sdr->phy.pluto_tx_buffer[0 + i] = 0xffff;
        sdr->phy.pluto_tx_buffer[10 + i] = 0xffff;
    }

    std::cout << "OFDM TX prepared, samples = "
              << ofdm.ofdm_tx_samples.size() << std::endl;

    sdr->test_ofdm = ofdm;
}

void process_realtime_ofdm(sdr_global_t *sdr)
{
    if (sdr->phy.raw_samples.empty()) {
        return;
    }

    test_set_t &ofdm = sdr->test_bpsk_ofdm;
    ofdm.ofdm_rx_samples = sdr->phy.raw_samples;

    if (ofdm.params.fft_size == 0) {
        ofdm.params = init_ofdm_params();
    }

    const int Nc = ofdm.params.fft_size;
    const int cp_len = ofdm.params.cp_len;
    const int sym_len = Nc + cp_len;
    if (Nc <= 0 || cp_len <= 0 || static_cast<int>(ofdm.ofdm_rx_samples.size()) < sym_len) {
        return;
    }

    ofdm_cp_sync(
        ofdm.ofdm_rx_samples,
        Nc,
        cp_len,
        ofdm.ofdm_sync_metric
    );

    ofdm.ofdm_sync_metric_max = 0.0;
    for (double v : ofdm.ofdm_sync_metric) {
        if (v > ofdm.ofdm_sync_metric_max) {
            ofdm.ofdm_sync_metric_max = v;
        }
    }

    double best_metric = 0.0;
    const int start = find_ofdm_symbol_start(
        ofdm.ofdm_rx_samples,
        ofdm.params,
        best_metric
    );

    ofdm.detected_symbol_start = start;
    ofdm.detected_cp_metric = best_metric;
    if (best_metric > ofdm.ofdm_sync_metric_max) {
        ofdm.ofdm_sync_metric_max = best_metric;
    }

    const int symbols_in_buffer =
        (static_cast<int>(ofdm.ofdm_rx_samples.size()) - start) / sym_len;
    ofdm.detected_symbols_in_buffer = std::max(0, symbols_in_buffer);
    if (ofdm.detected_symbols_in_buffer <= 0) {
        return;
    }

    ofdm.rx_data_symbols.clear();
    ofdm.ofdm_synced_time.clear();
    ofdm.ofdm_symbol_no_cp.clear();
    ofdm.fft_symbol.clear();
    ofdm.fft_magnitude.clear();

    for (int s = 0; s < ofdm.detected_symbols_in_buffer; s++)
    {
        const int base = start + s * sym_len;
        if (base + sym_len > static_cast<int>(ofdm.ofdm_rx_samples.size())) {
            break;
        }

        for (int i = 0; i < sym_len; i++) {
            ofdm.ofdm_synced_time.push_back(ofdm.ofdm_rx_samples[base + i]);
        }

        std::vector<std::complex<double>> symbol_no_cp(Nc);
        for (int i = 0; i < Nc; i++) {
            symbol_no_cp[i] = ofdm.ofdm_rx_samples[base + cp_len + i];
        }

        std::vector<std::complex<double>> freq = fft(symbol_no_cp);

        std::complex<double> pilot_sum = 0.0;
        for (int i = 0; i < static_cast<int>(ofdm.params.pilot_carriers.size()); i++) {
            pilot_sum += freq[ofdm.params.pilot_carriers[i]];
        }

        if (std::abs(pilot_sum) > 1e-12) {
            const double phase = std::arg(pilot_sum);
            const std::complex<double> rot = std::exp(std::complex<double>(0.0, -phase));
            for (int i = 0; i < static_cast<int>(freq.size()); i++) {
                freq[i] *= rot;
            }
        }

        if (s == 0) {
            ofdm.ofdm_symbol_no_cp = symbol_no_cp;
            ofdm.fft_symbol = freq;
            ofdm.fft_magnitude.resize(freq.size());
            for (int i = 0; i < static_cast<int>(freq.size()); i++) {
                ofdm.fft_magnitude[i] = std::abs(freq[i]);
            }
        }

        for (int i = 0; i < static_cast<int>(ofdm.params.data_carriers.size()); i++) {
            ofdm.rx_data_symbols.push_back(
                freq[ofdm.params.data_carriers[i]]
            );
        }
    }

    if (ofdm.rx_data_symbols.size() > ofdm.modulated_symbols.size()) {
        ofdm.rx_data_symbols.resize(ofdm.modulated_symbols.size());
    }

    ofdm.demod_bit_array = demodulate(ofdm.rx_data_symbols, 1);

    if (ofdm.demod_bit_array.size() > ofdm.bit_array.size()) {
        ofdm.demod_bit_array.resize(ofdm.bit_array.size());
    }

    sync_legacy_ofdm_view(ofdm);
    sdr->test_ofdm = ofdm;
}
void prepare_test_tx_buffer(sdr_global_t *sdr)
{
    // 1. Код Баркера
    std::cout << "Формируем код Баркера (13 бит)" << std::endl;
    std::vector<int> barker_real = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
    std::vector<int> barker_imag = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
    std::vector<std::complex<double>> barker_complex;
    for(int i = 0; i < (int)barker_real.size(); i++){
        barker_complex.push_back(std::complex(barker_real[i] * 1.1f, barker_imag[i] * 1.1f));
        //std::cout << barker_complex[i] << " ";
    }
    // std::cout << std::endl;

    // 2. "0X00Hello from user10" в ASCII\UTF-8 - 104 бита
    std::vector<int> hello_sibguti = {0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 
        1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 
        0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1, 
        1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1, 
        1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 
        0, 0, 0, 1, 1, 0, 0, 0, 0};

    std::cout << "Длина текста = " << hello_sibguti.size() << std::endl;

    // 3. Модуляция 4_2_QAM
    // std::vector<int> pam_4_data;
    // pam_4(hello_sibguti, pam_4_data);
    // std::cout << "pam_4_data = " << pam_4_data.size() << std::endl;

    // std::vector<std::complex<double>> modulated_data;
    // pam_4_to_qam_4_2(pam_4_data, modulated_data);
    // 3. Модуляция QPSK
    std::vector<std::complex<double>> modulated_data = modulate(hello_sibguti, 1);

    // 4. Объединяем Код Баркера с текстом (после модуляции)
    std::vector<std::complex<double>> frame_data;
    frame_data.reserve(barker_complex.size() + modulated_data.size());
    frame_data.insert(frame_data.end(), barker_complex.begin(), barker_complex.end());
    frame_data.insert(frame_data.end(), modulated_data.begin(), modulated_data.end());
    
    std::vector<std::complex<double>> summ_vector;
    for (int i = 0; i < 1; i++)
    {
        summ_vector.insert(summ_vector.end(), frame_data.begin(), frame_data.end());
    }
    // std::cout << "frame_data = " << summ_vector.size() << std::endl;
    // for (int i = 0; i < frame_data.size();i++){
    //     std::cout << frame_data[i] << " ";
    // }
    // std::cout << std::endl;
    std::cout << "summ_vector len = " << summ_vector.size() << std::endl;
    // 5. Апсемплинг и Формирующий фильтр
    int nsps = sdr->phy.Nsps;
    int syms = 5;
    double beta = 0.75;
    std::vector<std::complex<double>> upsampled = upsample(summ_vector, nsps);
    std::vector<double> filter = srrc(syms, beta, nsps, 0.0f);
    sdr->test_rx_sdr.pulse_shaped = convolve(upsampled, filter);
    for (int i = 0; i < (int)sdr->test_rx_sdr.pulse_shaped.size(); i++)
    {
        sdr->test_rx_sdr.samples_to_tx.push_back({  int(sdr->test_rx_sdr.pulse_shaped[i].real() * 2000) << 4, 
                                                    int(sdr->test_rx_sdr.pulse_shaped[i].imag() * 2000) << 4});
    }
    std::cout << "pulse размер = " << sdr->test_rx_sdr.pulse_shaped.size() << std::endl;

    int j = 0;
    const int tx_words = 2 * sdr->sdr_config.buffer_size;
    for (int i = 12; i + 1 < tx_words; i += 2)
    {
        if(j < (int)sdr->test_rx_sdr.pulse_shaped.size()){
            
            sdr->phy.pluto_tx_buffer[i] = sdr->test_rx_sdr.samples_to_tx[j].real();
            sdr->phy.pluto_tx_buffer[i + 1] = sdr->test_rx_sdr.samples_to_tx[j].imag();
            j++;
        }
        else
        {
            sdr->phy.pluto_tx_buffer[i] = int(3000);
            sdr->phy.pluto_tx_buffer[i + 1] = int(3000);
        }
    }

    //  Подготовим Флаги для Timestamp поля.
    for(size_t i = 0; i < 2; i++)
    {
        sdr->phy.pluto_tx_buffer[0 + i] = 0xffff;
        // 8 x timestamp words
        sdr->phy.pluto_tx_buffer[10 + i] = 0xffff;
    }


}

void test_bpsk_ofdm_loopback(sdr_global_t *sdr)
{
    test_set_t &ofdm = sdr->test_bpsk_ofdm;
    ofdm = test_set_t();

    std::vector<int> hello_sibguti = {0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1,
        1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0,
        0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1,
        1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1,
        1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0,
        0};

    ofdm.bit_array = hello_sibguti;
    ofdm.params = init_ofdm_params();

    ofdm.modulated_symbols = modulate(ofdm.bit_array, 1);
    ofdm.ofdm_tx_samples = ofdm_modulate(ofdm.modulated_symbols, ofdm.params);
    ofdm.ofdm_rx_samples = ofdm.ofdm_tx_samples;
    ofdm.rx_data_symbols = ofdm_demodulate(ofdm.ofdm_rx_samples, ofdm.params);

    if (ofdm.rx_data_symbols.size() > ofdm.modulated_symbols.size()) {
        ofdm.rx_data_symbols.resize(ofdm.modulated_symbols.size());
    }

    ofdm.demod_bit_array = demodulate(ofdm.rx_data_symbols, 1);
    if (ofdm.demod_bit_array.size() > ofdm.bit_array.size()) {
        ofdm.demod_bit_array.resize(ofdm.bit_array.size());
    }

    ofdm.carrier_map.assign(ofdm.params.fft_size, 0.0);
    for (int i = 0; i < static_cast<int>(ofdm.params.data_carriers.size()); i++) {
        ofdm.carrier_map[ofdm.params.data_carriers[i]] = 1.0;
    }
    for (int i = 0; i < static_cast<int>(ofdm.params.pilot_carriers.size()); i++) {
        ofdm.carrier_map[ofdm.params.pilot_carriers[i]] = 2.0;
    }

    const int sym_len = ofdm.params.fft_size + ofdm.params.cp_len;
    if (static_cast<int>(ofdm.ofdm_rx_samples.size()) >= sym_len) {
        ofdm.ofdm_symbol_no_cp.resize(ofdm.params.fft_size);
        for (int i = 0; i < ofdm.params.fft_size; i++) {
            ofdm.ofdm_symbol_no_cp[i] = ofdm.ofdm_rx_samples[ofdm.params.cp_len + i];
        }

        ofdm.fft_symbol = fft(ofdm.ofdm_symbol_no_cp);
        ofdm.fft_magnitude.resize(ofdm.fft_symbol.size());
        for (int i = 0; i < static_cast<int>(ofdm.fft_symbol.size()); i++) {
            ofdm.fft_magnitude[i] = std::abs(ofdm.fft_symbol[i]);
        }
    }

    ofdm.detected_symbol_start = 0;
    ofdm.detected_symbols_in_buffer = static_cast<int>(ofdm.ofdm_rx_samples.size()) / sym_len;
    ofdm.detected_cp_metric = 1.0;

    sync_legacy_ofdm_view(ofdm);
    sdr->test_ofdm = ofdm;

    std::cout << "OFDM BPSK TX bits = " << ofdm.bit_array.size() << std::endl;
    std::cout << "OFDM BPSK RX bits = " << ofdm.demod_bit_array.size() << std::endl;

    int success_counter = 0;
    int compare_size = std::min(
        static_cast<int>(ofdm.bit_array.size()),
        static_cast<int>(ofdm.demod_bit_array.size())
    );
    for (int i = 0; i < compare_size; i++) {
        if (ofdm.bit_array[i] == ofdm.demod_bit_array[i]) {
            success_counter++;
        }
    }

    if (compare_size > 0) {
        std::cout << "OFDM BPSK Success rate = "
                  << (success_counter * 100.0 / compare_size) << "%"
                  << std::endl;
    }
}

void test_ofdm_bpsk(sdr_global_t *sdr)
{
    // 1. Генерируем случайные биты
    sdr->test_ofdm.bit_array = generate_bit_array(128);
    // 2. BPSK модуляция
    sdr->test_ofdm.ofdm_tx_symbols = modulate(sdr->test_ofdm.bit_array, 1);
    // 3. OFDM модуляция
    sdr->test_ofdm.ofdm_tx_time = ofdm_modulate(sdr->test_ofdm.ofdm_tx_symbols, 8);
    // 4. OFDM демодуляция
    sdr->test_ofdm.ofdm_rx_symbols = ofdm_demodulate(sdr->test_ofdm.ofdm_tx_time, 8);
    // 5. Демодуляция обратно в биты
    sdr->test_ofdm.demod_bit_array = demodulate(sdr->test_ofdm.ofdm_rx_symbols, 1);
    // 6. Проверка успешности
    int success_counter = 0;
    int compare_size = std::min(
        (int)sdr->test_ofdm.bit_array.size(),
        (int)sdr->test_ofdm.demod_bit_array.size()
    );

    for (int i = 0; i < compare_size; i++) {
        if (sdr->test_ofdm.bit_array[i] == sdr->test_ofdm.demod_bit_array[i]) {
            success_counter++;
        }
    }

    std::cout << "OFDM BPSK success: "
              << success_counter << " / "
              << compare_size << std::endl;
}

void test_ofdm_simple(sdr_global_t *sdr)
{
    sdr->test_ofdm = test_set_t();
    
    // 1. Параметры "идеального" теста
    int Nc = 16; // число поднесущих
    int cp_len = Nc / 8; // длина CP = 2
    int fake_shift = 3; // искусственный сдвиг начала пакета
    sdr->test_ofdm.ofdm_nc = Nc;
    sdr->test_ofdm.ofdm_cp = cp_len;
    
    // 2. Фиксированные биты
    // Ровно 16 бит -> 16 BPSK символов -> 1 OFDM символ
    sdr->test_ofdm.bit_array = {
        1, 0, 1, 0,
        1, 1, 0, 0,
        1, 0, 0, 1,
        1, 1, 0, 1
    };
    
    // 3. Явная BPSK модуляция
    // Не используем modulate(...), чтобы не было путаницы
    sdr->test_ofdm.ofdm_tx_symbols.clear();
    bpsk(sdr->test_ofdm.bit_array, sdr->test_ofdm.ofdm_tx_symbols);
    
    // 4. OFDM модуляция
    sdr->test_ofdm.ofdm_tx_time = ofdm_modulate(
        sdr->test_ofdm.ofdm_tx_symbols,
        Nc
    );
    
    // 5. Формируем "принятый" сигнал:
    // несколько нулей + идеальный OFDM сигнал + несколько нулей
    sdr->test_ofdm.ofdm_rx_time.clear();
    for (int i = 0; i < fake_shift; i++) {
        sdr->test_ofdm.ofdm_rx_time.push_back(std::complex<double>(0.0, 0.0));
    }
    sdr->test_ofdm.ofdm_rx_time.insert(
        sdr->test_ofdm.ofdm_rx_time.end(),
        sdr->test_ofdm.ofdm_tx_time.begin(),
        sdr->test_ofdm.ofdm_tx_time.end()
    );

    for (int i = 0; i < 4; i++) {
        sdr->test_ofdm.ofdm_rx_time.push_back(std::complex<double>(0.0, 0.0));
    }
    // 6. Синхронизация по CP
    sdr->test_ofdm.ofdm_start_index = ofdm_cp_sync(
        sdr->test_ofdm.ofdm_rx_time,
        Nc,
        cp_len,
        sdr->test_ofdm.ofdm_sync_metric
    );

    sdr->test_ofdm.ofdm_sync_metric_max = 0.0;
    for (double v : sdr->test_ofdm.ofdm_sync_metric) {
        if (v > sdr->test_ofdm.ofdm_sync_metric_max) {
            sdr->test_ofdm.ofdm_sync_metric_max = v;
        }
    }
    // 7. Вырезаем символ с найденного места
    sdr->test_ofdm.ofdm_synced_time.clear();

    int start = sdr->test_ofdm.ofdm_start_index;
    int needed = (int)sdr->test_ofdm.ofdm_tx_time.size();

    for (int i = 0; i < needed; i++) {
        if (start + i < (int)sdr->test_ofdm.ofdm_rx_time.size()) {
            sdr->test_ofdm.ofdm_synced_time.push_back(
                sdr->test_ofdm.ofdm_rx_time[start + i]
            );
        }
    }

    
    // 8. OFDM демодуляция
    
    sdr->test_ofdm.ofdm_rx_symbols = ofdm_demodulate(
        sdr->test_ofdm.ofdm_synced_time,
        Nc
    );

    
    // 9. Демодуляция BPSK обратно в биты
    
    sdr->test_ofdm.demod_bit_array.clear();
    demod_bpsk(sdr->test_ofdm.ofdm_rx_symbols, sdr->test_ofdm.demod_bit_array);

    
    // 10. Проверка результата
    
    int compare_size = std::min(
        (int)sdr->test_ofdm.bit_array.size(),
        (int)sdr->test_ofdm.demod_bit_array.size()
    );

    int success_counter = 0;
    for (int i = 0; i < compare_size; i++) {
        if (sdr->test_ofdm.bit_array[i] == sdr->test_ofdm.demod_bit_array[i]) {
            success_counter++;
        }
    }

    std::cout << "OFDM ideal test:" << std::endl;
    std::cout << "Nc = " << Nc << ", CP = " << cp_len << std::endl;
    std::cout << "Detected start index = " << sdr->test_ofdm.ofdm_start_index << std::endl;
    std::cout << "Decoded bits = " << compare_size << std::endl;
    std::cout << "Success = " << success_counter << " / " << compare_size << std::endl;
}

void test_rx_bpsk_barker13(sdr_global_t *sdr)
{
    std::vector<int> hello_sibguti = {0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 
        1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 
        0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1, 
        1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1, 
        1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 
        0};
    sdr->test_bpsk_barker13.bit_array = hello_sibguti;
    int buffer_size = sdr->sdr_config.buffer_size;
    int sample_rate = sdr->sdr_config.rx_sample_rate;
    int nsps = sdr->phy.Nsps;
    
    // 1. Кладем сэмплы в буффер (по размеру буфера)
    int target_idx = 8200;
    for (int i = target_idx; i < target_idx + buffer_size; i++){
        sdr->test_bpsk_barker13.channel_samples.push_back(test_rx_samples_bpsk_barker13[i] / std::pow(2, 11));
    }

    // 2. Согласованный фильтр (SRRC)
    int syms = 5;
    double beta = 0.75;
    std::vector<double> filter = srrc(syms, beta, nsps, 0.0f);
    sdr->test_bpsk_barker13.matched_samples = convolve(sdr->test_bpsk_barker13.channel_samples, filter);

    // 3. Символьная синхронизация \ downsampling
    sdr->test_bpsk_barker13.ted_samples = clock_recovery_mueller_muller(sdr->test_bpsk_barker13.matched_samples, nsps);

    // 4. Частотная синхронизация (Costas Loop)
    sdr->test_bpsk_barker13.costas_samples = costas_loop_bpsk(sdr->test_bpsk_barker13.ted_samples);
    
    // 4.5 Нормируем к единице
    double max = 0.0f;
    sdr->test_bpsk_barker13.quantalph.resize(sdr->test_bpsk_barker13.costas_samples.size());
    for (int i = 0; i < sdr->test_bpsk_barker13.costas_samples.size(); i++) {
        if(sdr->test_bpsk_barker13.costas_samples[i].real() > max){
            max = sdr->test_bpsk_barker13.costas_samples[i].real();
        }
    }
    for (int i = 0; i < sdr->test_bpsk_barker13.costas_samples.size(); i++) {
        sdr->test_bpsk_barker13.quantalph[i] = sdr->test_bpsk_barker13.costas_samples[i] / max;
    }
    // 5. Корреляция по Баркеру
    std::vector<int> barker_real = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
    std::vector<int> barker_imag = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
    std::vector<std::complex<double>> barker_complex;
    for(int i = 0; i < (int)barker_real.size(); i++){
        barker_complex.push_back(std::complex(barker_real[i] * 1.1f, barker_imag[i] * 1.1f));
    }
    sdr->test_bpsk_barker13.barker_correlation = correlate(sdr->test_bpsk_barker13.quantalph, barker_complex);
    int barker_index = 0;
    double max_threashold = 8;
    for (int i = 0; i < sdr->test_bpsk_barker13.barker_correlation.size(); i++)
    {
        if( sdr->test_bpsk_barker13.barker_correlation[i].real() >= max_threashold || 
            sdr->test_bpsk_barker13.barker_correlation[i].imag() >= max_threashold)
        {
            barker_index = i;
            std::cout << "Баркер найден на индексе " << barker_index << std::endl;
        }
    }
    
    int val = 0;
    int compare = 0;

    for (int i = barker_index + 13; i < barker_index + 13 + 176; i++)
    {
        compare = i - (barker_index + 13);
        if (sdr->test_bpsk_barker13.quantalph[i].real() > 0)
        {
            val = 1;
        }
        else {
            val = 0;
        }
        sdr->test_bpsk_barker13.demod_bit_array.push_back(val);
        
        if(compare % 8 == 0){
            std::cout << " ";
        }
        std::cout << val;
    }

    std::cout << std::endl;

    std::cout << "Размер отправленного массива = " << sdr->test_bpsk_barker13.bit_array.size() << std::endl;
    std::cout << "Размер полученного массива = " << sdr->test_bpsk_barker13.demod_bit_array.size() << std::endl;
    int success_counter = 0;
    for (int i = 0; i < sdr->test_bpsk_barker13.bit_array.size(); i++)
    {
        if(sdr->test_bpsk_barker13.bit_array[i] == sdr->test_bpsk_barker13.demod_bit_array[i]){
            success_counter++;
        }
    }
    std::cout << "Успешность декодирования = " << (success_counter / sdr->test_bpsk_barker13.demod_bit_array.size()) * 100 << "%" <<std::endl;
}

void calculate_test_set(sdr_global_t *sdr)
{
    sdr->test_set.N = sdr->test_set.Nbit / sdr->test_set.MO;
    std::cout << "sdr->test_set.N = " << sdr->test_set.N << std::endl;
    sdr->test_set.xAxis.resize(sdr->test_set.N);
    sdr->test_set.xAxis_upsampled.resize(sdr->test_set.N * sdr->test_set.symb_size); 
    std::iota(sdr->test_set.xAxis.begin(), sdr->test_set.xAxis.end(), 0);
    std::iota(sdr->test_set.xAxis_upsampled.begin(), sdr->test_set.xAxis_upsampled.end(), 0);
    // 2. Модуляция\манипуляция BPSK\QPSK\N_QAM и др
    sdr->test_set.modulated_array = modulate(sdr->test_set.bit_array, sdr->test_set.MO);
    for (int i = 0; i < (int)sdr->test_set.modulated_array.size(); i++){
        std::cout << sdr->test_set.modulated_array[i];
    }
    std::cout << std::endl;

    // 3. Формирование Символов (upsampling)
    sdr->test_set.upsampled_bit_array = upsample(sdr->test_set.modulated_array, sdr->test_set.symb_size);

    // 4. Pulse shaping (формирующий фильтр matched filter)
    sdr->test_set.pulse_shaped = pulse_shaping(sdr->test_set.upsampled_bit_array, 0, sdr->test_set.symb_size);
    for (int i = 0; i < (int)sdr->test_set.pulse_shaped.size(); i++){
        std::cout << sdr->test_set.pulse_shaped[i] << " "; 
    }
    std::cout << "" << std::endl;

    // 5. Channel
    // sdr->test_set.channel_samples;

    // 5. Matched filter
    std::cout << "5. Matched filter" << std::endl;
    sdr->test_set.matched_samples = pulse_shaping(sdr->test_set.pulse_shaped, 0, sdr->test_set.symb_size);
    for (int i = 0; i < (int)sdr->test_set.matched_samples.size(); i++){
        std::cout << sdr->test_set.matched_samples[i] << " "; 
    }
    std::cout << "" << std::endl;

    std::cout << "6. TED" << std::endl;
    // sdr->test_set.ted_err_idx = ted(sdr->test_set.matched_samples, sdr->test_set.symb_size);
    sdr->test_set.ted_samples =clock_recovery_mueller_muller(sdr->test_set.matched_samples, sdr->test_set.symb_size);
    sdr->test_set.ted_indexes.resize(sdr->test_set.N * sdr->test_set.symb_size);
    for (int i = 0; i < (int)sdr->test_set.ted_err_idx.size(); i++){
        sdr->test_set.ted_indexes[sdr->test_set.ted_err_idx[i]] = 10;
        std::cout << sdr->test_set.ted_err_idx[i] << " ";
    }
    std::cout << "" << std::endl;
    for (int i = 0; i < (int)sdr->test_set.ted_samples.size(); i++){
        std::cout << sdr->test_set.ted_samples[i] << " ";
    }
    std::cout << "" << std::endl;

    std::cout << "6. Costas Loop" << std::endl;
    sdr->test_set.costas_samples = costas_loop_bpsk(sdr->test_set.ted_samples);
    for (int i = 0; i < (int)sdr->test_set.costas_samples.size(); i++){
        std::cout << sdr->test_set.costas_samples[i] << " ";
    }
    std::cout << "" << std::endl;
}

void close_pluto_sdr(sdr_global_t *sdr)
{
    printf("Trying to close Pluto SDR\n");
        //stop streaming
    if(sdr->sdr || sdr->rxStream || sdr->txStream){
        SoapySDRDevice_deactivateStream(sdr->sdr, sdr->rxStream, 0, 0);
        SoapySDRDevice_deactivateStream(sdr->sdr, sdr->txStream, 0, 0);

        //shutdown the stream
        SoapySDRDevice_closeStream(sdr->sdr, sdr->rxStream);
        SoapySDRDevice_closeStream(sdr->sdr, sdr->txStream);

        //cleanup device handle
        SoapySDRDevice_unmake(sdr->sdr);
    }

    printf("Pluto SDR is closed. Streams are deactivated.\n");
}
