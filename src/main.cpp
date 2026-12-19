#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>
#include "core/LogParser.hpp"
#include "core/LogAnalytics.hpp"
#include "core/LogExporter.hpp"

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <cstring>
#include <random>
#include <cstdio>


static std::string g_dropped_file;

void dropCallback(GLFWwindow*, int count, const char** paths) {
    if (count > 0 && paths[0]) {
        g_dropped_file = paths[0];
    }
}



void generateSampleLog(const std::string& filename, size_t lines_count) {
    std::ofstream out(filename, std::ios::binary);
    const char* ips[] = {"192.168.1.10", "10.0.0.42", "172.16.254.1", "85.21.104.19", "91.108.56.130", "45.134.26.99"};
    const char* methods[] = {"GET", "POST", "PUT", "DELETE"};
    const char* urls[] = {"/api/v1/users", "/api/v1/orders", "/auth/login", "/static/app.js", "/api/v1/payments/webhook", "/health"};
    const int statuses[] = {200, 200, 200, 200, 201, 400, 401, 404, 500, 502};

    std::mt19937 rng(42);
    for (size_t i = 0; i < lines_count; ++i) {
        bool is_bot = (i % 3 == 0);
        const char* ip = is_bot ? "45.134.26.99" : ips[rng() % 5];
        const char* url = is_bot ? "/api/v1/payments/webhook" : urls[rng() % 6];
        int status = is_bot ? ((rng() % 3 == 0) ? 500 : 401) : statuses[rng() % 10];

        out << ip << " - - [19/Dec/2026:15:" << (10 + (i % 50)) << ":" << (10 + (i % 50)) << " +0500] \""
            << methods[rng() % 4] << " " << url << "?id=" << (rng() % 10000) << " HTTP/1.1\" "
            << status << " " << (128 + (rng() % 8192)) << "\n";
    }
}

std::string formatBytes(uint64_t bytes) {
    char buf[64];
    if (bytes >= 1024ULL * 1024 * 1024) {
        std::snprintf(buf, sizeof(buf), "%.2f ГБ", bytes / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024ULL * 1024) {
        std::snprintf(buf, sizeof(buf), "%.2f МБ", bytes / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.2f КБ", bytes / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%llu Б", static_cast<unsigned long long>(bytes));
    }
    return buf;
}

int main() {
    if (!glfwInit()) return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1360, 820, "Log & Data Inspector (C++20 / Dear ImGui)", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glfwSetDropCallback(window, dropCallback);

    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());

    ImGui::StyleColorsDark();
    ImGui::GetStyle().FrameRounding = 4.0f;

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    LogParser parser;
    AnalyticsReport report;
    char filepath_buf[512] = "sample_access.log";
    char search_buf[256] = "";
    int status_filter = 0;

    std::vector<size_t> filtered_indices;
    bool need_refilter = false;
    bool was_parsing = false;
    bool switch_to_logs_tab = false;
    std::string export_status_msg;


    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        if (!g_dropped_file.empty() && !parser.isParsing()) {
            std::strncpy(filepath_buf, g_dropped_file.c_str(), sizeof(filepath_buf) - 1);
            filepath_buf[sizeof(filepath_buf) - 1] = '\0';
            g_dropped_file.clear();
            export_status_msg.clear();
            parser.parseAsync(filepath_buf);
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("MainWorkspace", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

        ImGui::Text("Путь к лог-файлу:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(350);
        ImGui::InputText("##filepath", filepath_buf, sizeof(filepath_buf));

        ImGui::SameLine();
        bool is_parsing = parser.isParsing();
        if (is_parsing) ImGui::BeginDisabled();

        if (ImGui::Button("Загрузить и распарсить")) {
            parser.parseAsync(filepath_buf);
        }
        ImGui::SameLine();
        if (ImGui::Button("Создать тест (500 000 строк)")) {
            generateSampleLog("sample_access.log", 500000);
            std::strcpy(filepath_buf, "sample_access.log");
            parser.parseAsync(filepath_buf);
        }

        if (is_parsing) ImGui::EndDisabled();

        if (was_parsing && !is_parsing) {
            need_refilter = true;
            report = LogAnalytics::buildReport(parser.getRecords(), 10);
        }
        was_parsing = is_parsing;

        if (is_parsing) {
            ImGui::ProgressBar(parser.getProgress(), ImVec2(-1, 22), "Парсинг файла...");
        } else if (!parser.getError().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Ошибка: %s", parser.getError().c_str());
        } else if (!parser.getRecords().empty()) {
            ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f),
                "Готово! Спарсено строк: %zu | Время: %.2f мс | Уникальных IP: %zu | Трафик: %s",
                parser.getRecords().size(), parser.getElapsedMs(), report.unique_ips, formatBytes(report.total_bytes).c_str());
        }

        ImGui::Separator();

        if (ImGui::BeginTabBar("MainTabs")) {
            ImGuiTabItemFlags logs_tab_flags = switch_to_logs_tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            switch_to_logs_tab = false;

            if (ImGui::BeginTabItem("Просмотр логов", nullptr, logs_tab_flags)) {
                ImGui::Text("Фильтр статуса:");
                ImGui::SameLine();
                if (ImGui::RadioButton("Все", &status_filter, 0)) need_refilter = true;
                ImGui::SameLine();
                if (ImGui::RadioButton("2xx (OK)", &status_filter, 1)) need_refilter = true;
                ImGui::SameLine();
                if (ImGui::RadioButton("4xx (Client Error)", &status_filter, 2)) need_refilter = true;
                ImGui::SameLine();
                if (ImGui::RadioButton("5xx (Server Error)", &status_filter, 3)) need_refilter = true;

                ImGui::SameLine();
                ImGui::Text("   Поиск (URL / IP):");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(260);
                if (ImGui::InputText("##search", search_buf, sizeof(search_buf))) {
                    need_refilter = true;
                }
                if (need_refilter && !is_parsing) {
                    filtered_indices.clear();
                    const auto& records = parser.getRecords();
                    std::string_view query(search_buf);

                    for (size_t i = 0; i < records.size(); ++i) {
                        const auto& r = records[i];
                        if (status_filter == 1 && (r.status_code < 200 || r.status_code >= 300)) continue;
                        if (status_filter == 2 && (r.status_code < 400 || r.status_code >= 500)) continue;
                        if (status_filter == 3 && (r.status_code < 500 || r.status_code >= 600)) continue;

                        if (!query.empty()) {
                            if (r.url.find(query) == std::string::npos && r.ip.find(query) == std::string::npos) {
                                continue;
                            }
                        }
                        filtered_indices.push_back(i);
                    }
                    need_refilter = false;
                }

                ImGui::Text("Показано записей: %zu", filtered_indices.size());
                ImGui::Separator();

                
                if (!filtered_indices.empty() && !is_parsing) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Экспорт выборки в CSV")) {
                        size_t exported = 0;
                        if (LogExporter::exportToCsv("filtered_export.csv", parser.getRecords(), filtered_indices, exported)) {
                            export_status_msg = "Сохранено " + std::to_string(exported) + " строк в filtered_export.csv";
                        } else {
                            export_status_msg = "Ошибка записи в filtered_export.csv";
                        }
                    }
                    if (!export_status_msg.empty()) {
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "| %s", export_status_msg.c_str());
                    }
                }

                if (ImGui::BeginTable("LogsTable", 6,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) {

                    ImGui::TableSetupScrollFreeze(0, 1);
                    ImGui::TableSetupColumn("IP Адрес", ImGuiTableColumnFlags_WidthFixed, 140.0f);
                    ImGui::TableSetupColumn("Время", ImGuiTableColumnFlags_WidthFixed, 210.0f);
                    ImGui::TableSetupColumn("Метод", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                    ImGui::TableSetupColumn("URL", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("Статус", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                    ImGui::TableSetupColumn("Байт", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                    ImGui::TableHeadersRow();

                    const auto& records = parser.getRecords();
                    ImGuiListClipper clipper;
                    clipper.Begin(static_cast<int>(filtered_indices.size()));

                    while (clipper.Step()) {
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                            const auto& rec = records[filtered_indices[row]];
                            ImGui::TableNextRow();

                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(rec.ip.c_str());

                            ImGui::TableSetColumnIndex(1);
                            ImGui::TextUnformatted(rec.timestamp.c_str());

                            ImGui::TableSetColumnIndex(2);
                            ImGui::TextUnformatted(rec.method.c_str());

                            ImGui::TableSetColumnIndex(3);
                            ImGui::TextUnformatted(rec.url.c_str());

                            ImGui::TableSetColumnIndex(4);
                            if (rec.status_code >= 500) {
                                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%d", rec.status_code);
                            } else if (rec.status_code >= 400) {
                                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%d", rec.status_code);
                            } else {
                                ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "%d", rec.status_code);
                            }

                            ImGui::TableSetColumnIndex(5);
                            ImGui::Text("%llu", static_cast<unsigned long long>(rec.bytes_sent));
                        }
                    }
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Аналитика и аномалии")) {
                if (report.total_requests == 0) {
                    ImGui::TextDisabled("Сначала загрузите или сгенерируйте лог-файл для анализа.");
                } else {
                    float total_f = static_cast<float>(report.total_requests);

                    ImGui::Spacing();
                    ImGui::Text("Сводка по кодам ответа HTTP:");
                    ImGui::Columns(4, "StatusSummaryCols", true);

                    ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "2xx Успешно");
                    ImGui::Text("%zu (%.1f%%)", report.count_2xx, (report.count_2xx / total_f) * 100.0f);
                    ImGui::NextColumn();

                    ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "3xx Редиректы");
                    ImGui::Text("%zu (%.1f%%)", report.count_3xx, (report.count_3xx / total_f) * 100.0f);
                    ImGui::NextColumn();

                    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "4xx Ошибки клиента");
                    ImGui::Text("%zu (%.1f%%)", report.count_4xx, (report.count_4xx / total_f) * 100.0f);
                    ImGui::NextColumn();

                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "5xx Сбои сервера");
                    ImGui::Text("%zu (%.1f%%)", report.count_5xx, (report.count_5xx / total_f) * 100.0f);
                    ImGui::Columns(1);

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Columns(2, "AnalyticsTablesCols", false);

                    ImGui::Text("Топ-10 активных IP (поиск парсеров и DDoS):");
                    if (ImGui::BeginTable("TopIpsTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                        ImGui::TableSetupColumn("IP Адрес", ImGuiTableColumnFlags_WidthFixed, 130.0f);
                        ImGui::TableSetupColumn("Запросы", ImGuiTableColumnFlags_WidthFixed, 95.0f);
                        ImGui::TableSetupColumn("Ошибки", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                        ImGui::TableSetupColumn("Статус риска", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Действие", ImGuiTableColumnFlags_WidthFixed, 85.0f);
                        ImGui::TableHeadersRow();

                        for (size_t i = 0; i < report.top_ips.size(); ++i) {
                            const auto& item = report.top_ips[i];
                            float share = (item.requests / total_f) * 100.0f;
                            float err_rate = (item.requests > 0) ? (static_cast<float>(item.error_requests) / item.requests) * 100.0f : 0.0f;

                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(item.ip.c_str());

                            ImGui::TableSetColumnIndex(1);
                            ImGui::Text("%zu (%.1f%%)", item.requests, share);

                            ImGui::TableSetColumnIndex(2);
                            ImGui::Text("%zu", item.error_requests);

                            ImGui::TableSetColumnIndex(3);
                            if (share > 20.0f || err_rate > 60.0f) {
                                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "АНОМАЛИЯ / БОТ");
                            } else {
                                ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "Норма");
                            }

                            ImGui::TableSetColumnIndex(4);
                            ImGui::PushID(static_cast<int>(i));
                            if (ImGui::SmallButton("Фильтр")) {
                                std::strncpy(search_buf, item.ip.c_str(), sizeof(search_buf) - 1);
                                search_buf[sizeof(search_buf) - 1] = '\0';
                                status_filter = 0;
                                need_refilter = true;
                                switch_to_logs_tab = true;
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }

                    ImGui::NextColumn();

                    ImGui::Text("Топ-10 эндпоинтов по сбоям (5xx):");
                    if (ImGui::BeginTable("TopUrlsTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                        ImGui::TableSetupColumn("Эндпоинт (URL)", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Всего", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                        ImGui::TableSetupColumn("Сбои 5xx", ImGuiTableColumnFlags_WidthFixed, 85.0f);
                        ImGui::TableSetupColumn("Действие", ImGuiTableColumnFlags_WidthFixed, 85.0f);
                        ImGui::TableHeadersRow();

                        for (size_t i = 0; i < report.top_broken_urls.size(); ++i) {
                            const auto& item = report.top_broken_urls[i];
                            ImGui::TableNextRow();

                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(item.url.c_str());

                            ImGui::TableSetColumnIndex(1);
                            ImGui::Text("%zu", item.requests);

                            ImGui::TableSetColumnIndex(2);
                            if (item.server_errors > 0) {
                                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%zu", item.server_errors);
                            } else {
                                ImGui::Text("0");
                            }

                            ImGui::TableSetColumnIndex(3);
                            ImGui::PushID(1000 + static_cast<int>(i));
                            if (ImGui::SmallButton("Фильтр")) {
                                std::strncpy(search_buf, item.url.c_str(), sizeof(search_buf) - 1);
                                search_buf[sizeof(search_buf) - 1] = '\0';
                                status_filter = 3;
                                need_refilter = true;
                                switch_to_logs_tab = true;
                            }
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                ImGui::Columns(1);
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        }
        ImGui::End();
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}