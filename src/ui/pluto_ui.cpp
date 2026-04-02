#include <vector>
#include <iostream>
#include <numeric>
#include <algorithm>

#include <GL/glew.h>
#include <SDL2/SDL.h>
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl2.h"
#include "imgui.h"
#include "implot.h"
#include "imgui_internal.h"

#include "bit_generation.h"
#include "pulse_shaping.h"
#include "modulation.h"
#include "math_operations.h"
#include "pluto_sdr_lib.h"
#include "pluto_ui.h"
#include "test_rx_samples_pam_qam4_2_barker13.h"
#include "test_rx_samples_bpsk_barker13.h"


void test_header(const char* label, void(*demo)(sdr_global_t *, test_set_t &),sdr_global_t *sdr, test_set_t &test_set) {
    if (ImGui::TreeNodeEx(label)) {
        demo(sdr, test_set);
        ImGui::TreePop();
    }
}


void run_gui(sdr_global_t *sdr)
{
    if(!sdr->sdr_config.is_tx){
        SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
        SDL_Window* window = SDL_CreateWindow(
            "Backend start", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            1920, 1080, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
        SDL_GLContext gl_context = SDL_GL_CreateContext(window);

        ImGui::CreateContext();
        ImPlot::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Включить Keyboard Controls
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Включить Gamepad Controls
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // Включить Docking
        // io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;       // Включить Multi-Viewport / Platform Windows. Позволяет работать "окнам" вне основного окна. 

        ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
        ImGui_ImplOpenGL3_Init("#version 330");

        // auto last_frame_time = std::chrono::steady_clock::now();
        while (sdr->running) {

            // Обработка event'ов (inputs, window resize, mouse moving, etc.)
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                // std::cout << "Processing some event: "<< event.type << " timestamp: " << event.motion.timestamp << std::endl;
                ImGui_ImplSDL2_ProcessEvent(&event);
                if (event.type == SDL_QUIT) {
                    sdr->running = false;
                }
            }

            // Start the Dear ImGui frame
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            ImGuiID dockspace_id = ImGui::GetID("My Dockspace");
            ImGuiViewport* viewport = ImGui::GetMainViewport();

            // Create settings
            if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
            {
                ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
                ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);
                ImGuiID dock_id_left = 0;
                ImGuiID dock_id_main = dockspace_id;
                ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Left, 0.20f, &dock_id_left, &dock_id_main);
                ImGuiID dock_id_left_top = 0;
                ImGuiID dock_id_left_bottom = 0;
                ImGui::DockBuilderSplitNode(dock_id_left, ImGuiDir_Up, 0.50f, &dock_id_left_top, &dock_id_left_bottom);
                ImGui::DockBuilderDockWindow("Main", dock_id_main);
                ImGui::DockBuilderDockWindow("Properties", dock_id_left_top);
                ImGui::DockBuilderDockWindow("Scene", dock_id_left_bottom);
                ImGui::DockBuilderFinish(dockspace_id);
            }
            ImGui::DockSpaceOverViewport(dockspace_id, viewport, ImGuiDockNodeFlags_PassthruCentralNode);

            show_global_menu_bar(sdr);
            show_properties_window(sdr);
            show_main_window(sdr);
            

            ImGui::Render();
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            SDL_GL_SwapWindow(window);
        }

        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImPlot::DestroyContext();
        ImGui::DestroyContext();
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
}

void show_global_menu_bar(sdr_global_t *sdr)
{
    if(ImGui::BeginMainMenuBar()){
        if (ImGui::BeginMenu("File"))
        {
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}


void show_properties_window(sdr_global_t *sdr)
{
    static int counter = 0;
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::Begin("Properties");
    if (ImGui::Button("Button"))
        counter++;
    ImGui::Text("counter = %d", counter);
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);
    ImGui::Text("Window size: %lfx%lf", ImGui::GetWindowSize().x, ImGui::GetWindowSize().y);
    ImGui::Separator();
    ImGui::Text("Signal Processing Status:");
    ImGui::Text("Raw samples: %zu", sdr->phy.raw_samples.size());
    ImGui::Text("Matched samples: %zu", sdr->phy.matched_samples.size());
    ImGui::Text("Symbol sync samples: %zu", sdr->phy.symb_sync_samples.size());
    ImGui::Text("Costas samples: %zu", sdr->phy.costas_sync_samples.size());
    ImGui::End();
}

void show_main_window(sdr_global_t *sdr)
{
    ImGui::Begin("Main", nullptr, ImGuiWindowFlags_MenuBar);
    if (ImGui::BeginTabBar("Main")) {
        if (ImGui::BeginTabItem("Real Time I/Q samples")) {
            if (!sdr->sdr_config.is_tx) {

                if (!sdr->phy.raw_samples.empty()) {
                    if (ImPlot::BeginPlot("Raw I/Q Samples (Time Domain)", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("Sample Index", "Amplitude");
                        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
                        std::vector<double> i_vals, q_vals;
                        size_t plot_size = std::min(sdr->phy.raw_samples.size(), (size_t)1000);
                        i_vals.reserve(plot_size);
                        q_vals.reserve(plot_size);
                        for (size_t i = 0; i < plot_size; i++) {
                            i_vals.push_back(sdr->phy.raw_samples[i].real());
                            q_vals.push_back(sdr->phy.raw_samples[i].imag());
                        }
                        ImPlot::PlotLine("I", i_vals.data(), i_vals.size());
                        ImPlot::PlotLine("Q", q_vals.data(), q_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.raw_samples.empty()) {
                    if (ImPlot::BeginPlot("Raw Samples Constellation", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("I","Q");
                        ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0);
                        ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0);
                        std::vector<double> i_vals, q_vals;
                        i_vals.reserve(sdr->phy.raw_samples.size());
                        q_vals.reserve(sdr->phy.raw_samples.size());
                        for (size_t i = 0; i < sdr->phy.raw_samples.size(); i++) {
                            i_vals.push_back(sdr->phy.raw_samples[i].real());
                            q_vals.push_back(sdr->phy.raw_samples[i].imag());
                        }
                        ImPlot::PlotScatter("Signal", i_vals.data(), q_vals.data(), i_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.matched_samples.empty()) {
                    if (ImPlot::BeginPlot("Matched Filter Output (Time Domain)", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("Sample Index", "Amplitude");
                        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
                        std::vector<double> i_vals, q_vals;
                        size_t plot_size = std::min(sdr->phy.matched_samples.size(), (size_t)1000);
                        i_vals.reserve(plot_size);
                        q_vals.reserve(plot_size);
                        for (size_t i = 0; i < plot_size; i++) {
                            i_vals.push_back(sdr->phy.matched_samples[i].real());
                            q_vals.push_back(sdr->phy.matched_samples[i].imag());
                        }
                        ImPlot::PlotLine("I", i_vals.data(), i_vals.size());
                        ImPlot::PlotLine("Q", q_vals.data(), q_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.matched_samples.empty()) {
                    if (ImPlot::BeginPlot("Matched Filter Constellation", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("I", "Q");
                        ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0);
                        ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0);
                        std::vector<double> i_vals, q_vals;
                        i_vals.reserve(sdr->phy.matched_samples.size());
                        q_vals.reserve(sdr->phy.matched_samples.size());
                        for (size_t i = 0; i < sdr->phy.matched_samples.size(); i++) {
                            i_vals.push_back(sdr->phy.matched_samples[i].real());
                            q_vals.push_back(sdr->phy.matched_samples[i].imag());
                        }
                        ImPlot::PlotScatter("Signal", i_vals.data(), q_vals.data(), i_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.symb_sync_samples.empty()) {
                    if (ImPlot::BeginPlot("Symbol Sync Output (Time Domain)", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("Sample Index", "Amplitude");
                        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
                        std::vector<double> i_vals, q_vals;
                        i_vals.reserve(sdr->phy.symb_sync_samples.size());
                        q_vals.reserve(sdr->phy.symb_sync_samples.size());
                        for (size_t i = 0; i < sdr->phy.symb_sync_samples.size(); i++) {
                            i_vals.push_back(sdr->phy.symb_sync_samples[i].real());
                            q_vals.push_back(sdr->phy.symb_sync_samples[i].imag());
                        }
                        ImPlot::PlotLine("I", i_vals.data(), i_vals.size());
                        ImPlot::PlotLine("Q", q_vals.data(), q_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.symb_sync_samples.empty()) {
                    if (ImPlot::BeginPlot("Symbol Sync Constellation", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("I", "Q");
                        ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0);
                        ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0);
                        std::vector<double> i_vals, q_vals;
                        i_vals.reserve(sdr->phy.symb_sync_samples.size());
                        q_vals.reserve(sdr->phy.symb_sync_samples.size());
                        for (size_t i = 0; i < sdr->phy.symb_sync_samples.size(); i++) {
                            i_vals.push_back(sdr->phy.symb_sync_samples[i].real());
                            q_vals.push_back(sdr->phy.symb_sync_samples[i].imag());
                        }
                        ImPlot::PlotScatter("Signal", i_vals.data(), q_vals.data(), i_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.costas_sync_samples.empty()) {
                    if (ImPlot::BeginPlot("Costas Loop Output (Time Domain)", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("Sample Index", "Amplitude");
                        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
                        std::vector<double> i_vals, q_vals;
                        i_vals.reserve(sdr->phy.costas_sync_samples.size());
                        q_vals.reserve(sdr->phy.costas_sync_samples.size());
                        for (size_t i = 0; i < sdr->phy.costas_sync_samples.size(); i++) {
                            i_vals.push_back(sdr->phy.costas_sync_samples[i].real());
                            q_vals.push_back(sdr->phy.costas_sync_samples[i].imag());
                        }
                        ImPlot::PlotLine("I", i_vals.data(), i_vals.size());
                        ImPlot::PlotLine("Q", q_vals.data(), q_vals.size());
                        ImPlot::EndPlot();
                    }
                }

                if (!sdr->phy.costas_sync_samples.empty()) {
                    if (ImPlot::BeginPlot("Costas Loop Constellation", ImVec2(-1, 250))) {
                        ImPlot::SetupAxes("I", "Q");
                        ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0);
                        ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0);
                        std::vector<double> i_vals, q_vals;
                        i_vals.reserve(sdr->phy.costas_sync_samples.size());
                        q_vals.reserve(sdr->phy.costas_sync_samples.size());
                        for (size_t i = 0; i < sdr->phy.costas_sync_samples.size(); i++) {
                            i_vals.push_back(sdr->phy.costas_sync_samples[i].real());
                            q_vals.push_back(sdr->phy.costas_sync_samples[i].imag());
                        }
                        ImPlot::PlotScatter("Signal", i_vals.data(), q_vals.data(), i_vals.size());
                        ImPlot::EndPlot();
                    }
                }
            } else {
                ImGui::Text("TX Mode - No signal processing available");
            }


            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Test: PAM, QAM 4_2, Barker13")) {
            // test_header("End2End test", show_test_sdr_set, sdr);
            // test_header("TX side", show_tx_data, sdr);
            // test_header("Pulse Shaping", test_pulse_shaping, sdr);
            // test_header("RX from SDR", test_rx_from_sdr, sdr);
            // test_header("Matched Filter", test_rx_from_sdr_matched_filter, sdr);
            // test_header("Coarse Freq Sync", test_rx_from_sdr_coarse_freq_sync, sdr);
            // test_header("Symbol Sync", test_rx_from_sdr_symbol_sync, sdr);
            // test_header("Frequency Sync", test_rx_from_sdr_freq_sync, sdr);
            // test_header("Barker Code Correlation", test_rx_from_sdr_barker_corr, sdr);
            
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Test: BPSK, Barker13")) {
            test_header("RX from SDR", test_rx_from_sdr, sdr, sdr->test_bpsk_barker13);
            // test_header("TX side", show_tx_data, sdr);
            // test_header("Pulse Shaping", test_pulse_shaping, sdr);
            test_header("Matched Filter", test_rx_from_sdr_matched_filter, sdr, sdr->test_bpsk_barker13);
            test_header("Symbol Sync", test_rx_from_sdr_symbol_sync, sdr, sdr->test_bpsk_barker13);
            test_header("Frequency Sync", test_rx_from_sdr_freq_sync, sdr, sdr->test_bpsk_barker13);
            test_header("Barker Code Correlation", test_rx_from_sdr_barker_corr, sdr, sdr->test_bpsk_barker13);
            test_header("Demodulation", test_rx_from_sdr_barker_demodulation, sdr, sdr->test_bpsk_barker13);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void show_tx_data(sdr_global_t *sdr)
{
    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Pulse Shaped", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.pulse_shaped,
                    sdr->test_rx_sdr.pulse_shaped.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.pulse_shaped,
                    sdr->test_rx_sdr.pulse_shaped.size());
        ImPlot::EndPlot();
                    

        ImPlot::BeginPlot("Samples to TX", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<int>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.samples_to_tx,
                    sdr->test_rx_sdr.samples_to_tx.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<int>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.samples_to_tx,
                    sdr->test_rx_sdr.samples_to_tx.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
}

void test_rx_from_sdr_barker_demodulation(sdr_global_t *sdr,  test_set_t &test_set)
{
    ImGui::Text("TX bits: ");
    for (int i = 0; i < test_set.bit_array.size(); i++){
        ImGui::Text("%d", test_set.bit_array[i]);
        ImGui::SameLine();
    }
    
    ImGui::Text(" ");

    ImGui::Text("RX (demodulated) bits: ");
    for (int i = 0; i < test_set.demod_bit_array.size(); i++){
        ImGui::Text("%d", test_set.demod_bit_array[i]);
        ImGui::SameLine();
    }
}

void test_rx_from_sdr(sdr_global_t *sdr, test_set_t &test_set)
{
    static int rows = 3;
    static int cols = 1;
    static float rratios[] = {5, 5, 5,};
    static float cratios[] = {5, 5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Several Buffers from RX SDR", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_rx_samples_bpsk_barker13,
                    test_rx_samples_bpsk_barker13.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_rx_samples_bpsk_barker13,
                    test_rx_samples_bpsk_barker13.size());
        ImPlot::EndPlot();


        ImPlot::BeginPlot("1 Buffer size = 1920 [samples]", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.channel_samples,
                    test_set.channel_samples.size());
        //ImPlot::SetNextLineStyle(ImVec4(0.0f, 10.0f, 0.0f, 1.0f), 2.0f);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.channel_samples,
                    test_set.channel_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("1 Buffer size = 1920 [samples] Constellation", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.channel_samples,
                test_set.channel_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
    
}

void test_rx_from_sdr_matched_filter(sdr_global_t *sdr, test_set_t &test_set)
{

    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Matched filter", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.matched_samples,
                    test_set.matched_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.matched_samples,
                    test_set.matched_samples.size());
        ImPlot::EndPlot();
        ImPlot::BeginPlot("Matched filter Constellation", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.matched_samples,
                test_set.matched_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }

}

void test_rx_from_sdr_coarse_freq_sync(sdr_global_t *sdr)
{
    static int rows = 5;
    static int cols = 1;
    static float rratios[] = {5, 5, 5, 5, 5};
    static float cratios[] = {5, 5, 5, 5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        // ImPlot::BeginPlot("FFT In", ImVec2());
        // ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        // ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        // ImPlot::PlotLineG(
        //             "I",
        //             [](int idx, void* data) {
        //                 auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
        //                 return ImPlotPoint(idx, vec[idx].real());
        //             },
        //             &sdr->test_rx_sdr.fft_in_samples,
        //             sdr->test_rx_sdr.fft_in_samples.size());
        // ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        // ImPlot::PlotLineG(
        //             "Q",
        //             [](int idx, void* data) {
        //                 auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
        //                 return ImPlotPoint(idx, vec[idx].imag());
        //             },
        //             &sdr->test_rx_sdr.fft_in_samples,
        //             sdr->test_rx_sdr.fft_in_samples.size());
        // ImPlot::EndPlot();

        ImPlot::BeginPlot("FFT Out", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.fft_out_samples,
                    sdr->test_rx_sdr.fft_out_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.fft_out_samples,
                    sdr->test_rx_sdr.fft_out_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("FFT abs()", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLine("Abs(fftshift(fft(samples)))", sdr->test_rx_sdr.fft_out_abs.data(), sdr->test_rx_sdr.fft_out_abs.size());
        ImPlot::EndPlot();

        
        ImPlot::BeginPlot("Coarse Freq Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_rx_sdr.coarsed_samples,
                sdr->test_rx_sdr.coarsed_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Coarse Freq Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.coarsed_samples,
                    sdr->test_rx_sdr.coarsed_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.coarsed_samples,
                    sdr->test_rx_sdr.coarsed_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Baseband shift Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_rx_sdr.shifted_before_cl,
                sdr->test_rx_sdr.shifted_before_cl.size());
        ImPlot::EndPlot();


        
        
        ImPlot::EndSubplots();
    }
}

void test_rx_from_sdr_symbol_sync(sdr_global_t *sdr, test_set_t &test_set)
{

    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("TED samples", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.ted_samples,
                    test_set.ted_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1], ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.ted_samples,
                    test_set.ted_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("TED samples Constellation", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.ted_samples,
                test_set.ted_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
        
    }

}

void test_rx_from_sdr_freq_sync(sdr_global_t *sdr,  test_set_t &test_set)
{

    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Costas Loop Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.costas_samples,
                test_set.costas_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Costas Loop Time", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.costas_samples,
                    test_set.costas_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.costas_samples,
                    test_set.costas_samples.size());
        ImPlot::EndPlot();
        

        ImPlot::EndSubplots();
    }

}

void test_pulse_shaping(sdr_global_t *sdr)
{
    test_srrc(sdr);
    test_hamming(sdr);
    test_sinc(sdr);
}

void test_rx_from_sdr_barker_corr(sdr_global_t *sdr,  test_set_t &test_set)
{
    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Нормировка по единице", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.quantalph,
                    test_set.quantalph.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.quantalph,
                    test_set.quantalph.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Barker correlation (13 bit)", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.barker_correlation,
                    test_set.barker_correlation.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.barker_correlation,
                    test_set.barker_correlation.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
}

void test_sinc(sdr_global_t *sdr)
{
    std::vector<double> x = linspace(-4, 4, 41);
    std::vector<double> val = sinc(x);
    ImPlot::BeginPlot("sinc()", ImVec2());
    ImPlot::PlotLine("Sinc", val.data(), val.size());
    ImPlot::EndPlot();
}

void test_srrc(sdr_global_t *sdr)
{

    if(ImPlot::BeginPlot("1. SRRC", ImVec2())){
        ImPlot::SetupAxisLimits(ImAxis_Y1, -1.0, 1.0);
        ImPlot::SetupAxisLimits(ImAxis_X1, 30.0, 70.0);
        //ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        int over_samp_rate = 10;
        int syms = 5;
        double beta[5] = {0, 0.25, 0.5, 0.75, 1};
        std::vector<double> s1 = srrc(syms, beta[0], over_samp_rate, 0);
        std::vector<double> s2 = srrc(syms, beta[1], over_samp_rate, 0);
        std::vector<double> s3 = srrc(syms, beta[2], over_samp_rate, 0);
        std::vector<double> s4 = srrc(syms, beta[3], over_samp_rate, 0);
        std::vector<double> s5 = srrc(syms, beta[4], over_samp_rate, 0);
        ImPlot::PlotLine("beta = 0",s1.data(),s1.size());
        ImPlot::PlotLine("beta = 0.25",s2.data(),s2.size());
        ImPlot::PlotLine("beta = 0.50",s3.data(),s3.size());
        ImPlot::PlotLine("beta = 0.75",s4.data(),s4.size());
        ImPlot::PlotLine("beta = 1",s5.data(),s5.size());
        ImPlot::EndPlot();
    }
}

void test_hamming(sdr_global_t *sdr)
{
    if (ImPlot::BeginPlot("Hamming", ImVec2()))
    {
        ImPlot::SetupAxisLimits(ImAxis_Y1, -1.0, 1.0);
        int M = 40;
        std::vector<double> s10 = hamming(M);
        ImPlot::PlotLine("Hamming",s10.data(),s10.size());
        ImPlot::EndPlot();
    }
}

void show_iq_scatter_plot(sdr_global_t *sdr, std::vector< std::complex<double> > &samples)
{
    // Отображаем на графике сэмплы
    {
        //ImVec2 plotSize(500, 600);
        //ImGui::Begin("Test for I/Q samples update in Scatter plot");
        ImVec2 win_size = ImGui::GetWindowSize();
        win_size.y -= 50;
        win_size.x -= 50;
        if (!samples.empty()) {
            ImPlot::BeginPlot("ConstellationPlot");
            ImPlot::SetupAxes("I","Q");
            ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 1.8); // Тип и размер точек
            ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec =
                        *static_cast<std::vector<std::complex<double>>*>(
                            data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &samples,
                samples.size());
            ImPlot::EndPlot();
        }
    
        //ImGui::End();
    }
}

void show_test_sdr_set(sdr_global_t *sdr)
{
    static int rows = 7;
    static int cols = 1;
    static float rratios[] = {5, 5, 5, 5, 5, 5, 5};
    static float cratios[] = {5, 5, 5, 5, 5, 5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_ShareItems | ImPlotSubplotFlags_NoLegend;
    // ImGui::CheckboxFlags("ImPlotSubplotFlags_LinkRows", (unsigned int*)&flags, ImPlotSubplotFlags_LinkRows);
    // ImGui::CheckboxFlags("ImPlotSubplotFlags_LinkCols", (unsigned int*)&flags, ImPlotSubplotFlags_LinkCols);
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("1. Generate bit array", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle);
        ImPlot::PlotStems("Mouse Y", sdr->test_set.xAxis.data(), sdr->test_set.bit_array.data(), sdr->test_set.N, 0);
        ImPlot::EndPlot();

        ImPlot::BeginPlot("2. Modulated Samples", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.modulated_array,
                sdr->test_set.modulated_array.size());
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].imag());
                },
                &sdr->test_set.modulated_array,
                sdr->test_set.modulated_array.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("2. Modulated Constellation", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::SetupAxisLimits(ImAxis_X1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_set.modulated_array,
                sdr->test_set.modulated_array.size());
        ImPlot::EndPlot();
    
        ImPlot::BeginPlot("3. Upsampling", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.upsampled_bit_array,
                sdr->test_set.upsampled_bit_array.size());
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].imag());
                },
                &sdr->test_set.upsampled_bit_array,
                sdr->test_set.upsampled_bit_array.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("4. Pulse shaping", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.pulse_shaped,
                sdr->test_set.pulse_shaped.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("6. TED", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -11.0, 11.0);
        ImPlot::PlotLineG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.matched_samples,
                sdr->test_set.matched_samples.size());
        ImPlot::PlotLineG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].imag());
                },
                &sdr->test_set.matched_samples,
                sdr->test_set.matched_samples.size());
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle);
        ImPlot::PlotStems("Stems 2", sdr->test_set.xAxis_upsampled.data(), sdr->test_set.ted_indexes.data(),sdr->test_set.ted_indexes.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("7. Costas Loop Constellation", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::SetupAxisLimits(ImAxis_X1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_set.costas_samples,
                sdr->test_set.costas_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }

}
