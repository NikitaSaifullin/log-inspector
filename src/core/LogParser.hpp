#pragma once
#include "LogRecord.hpp"
#include <vector>
#include <string>
#include <string_view>
#include <fstream>
#include <thread>
#include <mutex>
#include <atomic>
#include <charconv>
#include <chrono>
#include <filesystem>

class LogParser {
public:
    ~LogParser() {
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    void parseAsync(const std::string& filepath) {
        if (is_parsing_.load()) return;

        if (worker_.joinable()) {
            worker_.join();
        }

        is_parsing_.store(true);
        progress_.store(0.0f);
        elapsed_ms_.store(0.0);
        error_message_.clear();

        worker_ = std::thread([this, filepath]() {
            parseFileWorker(filepath);
        });
    }


    bool isParsing() const {return is_parsing_.load(); }
    float getProgress() const {return progress_.load(); }
    double getElapsedMs() const {return elapsed_ms_.load(); }
    const std::string& getError() const {return error_message_; }


    const std::vector<LogRecord>& getRecords() const {return records_; }
    
    static bool parseLine(std::string_view line, LogRecord& out) {
        size_t sp1 = line.find(' ');
        if (sp1 == std::string_view::npos) return false;
        out.ip = std::string(line.substr(0, sp1));


        size_t br_open = line.find('[', sp1);
        size_t br_close = line.find(']', br_open);
        if (br_open == std::string_view::npos || br_close == std::string_view::npos) return false;
        out.timestamp = std::string(line.substr(br_open + 1, br_close - br_open - 1));


        size_t q_open = line.find('"', br_close);
        size_t q_close = line.find('"', q_open + 1);
        if (q_open == std::string_view::npos || q_close == std::string_view::npos) return false;

        std::string_view req = line.substr(q_open + 1, q_close - q_open - 1);
        size_t req_sp1 = req.find(' ');
        if (req_sp1 == std::string_view::npos) return false;
        out.method = std::string(req.substr(0, req_sp1));

        size_t req_sp2 = req.find(' ', req_sp1 + 1);
        if (req_sp2 == std::string_view::npos) {
            out.url = std::string(req.substr(req_sp1 + 1));
        } else {
            out.url = std::string(req.substr(req_sp1 + 1, req_sp2 - req_sp1 - 1));
        }




        std::string_view tail = line.substr(q_close + 1);
        while (!tail.empty() && tail.front() == ' ') tail.remove_prefix(1);

        size_t st_sp = tail.find(' ');
        if (st_sp == std::string_view::npos) return false;

        std::string_view status_sv = tail.substr(0, st_sp);
        std::from_chars(status_sv.data(), status_sv.data() + status_sv.size(), out.status_code);

        tail.remove_prefix(st_sp + 1);
        while (!tail.empty() && tail.front() == ' ') tail.remove_prefix(1);

        size_t bytes_sp = tail.find(' ');
        std::string_view bytes_sv = (bytes_sp == std::string_view::npos) ? tail : tail.substr(0, bytes_sp);
        if (bytes_sv != "-") {
            std::from_chars(bytes_sv.data(), bytes_sv.data() + bytes_sv.size(), out.bytes_sent);
        } else {
            out.bytes_sent = 0;
        }

        return true;

    }

private:
    void parseFileWorker(const std::string& filepath) {
        auto start_time = std::chrono::high_resolution_clock::now();

        std::error_code ec;
        uintmax_t total_size = std::filesystem::file_size(filepath, ec);
        if (ec || total_size == 0) {
            error_message_ = "НЕ УДАЛОСЬ ОТКРЫТЬ ФАЙЛ ИЛИ ЖЕ ОН ПУСТ.";
            is_parsing_.store(false);
            return;
        }

        std::ifstream file(filepath, std::ios::binary);
        if (!file.is_open()) {
            error_message_ = "ОШИБКА ОТКРЫТИЯ ФАЙЛА.";
            is_parsing_.store(false);
            return;
        }


        std::vector<char> io_buffer(1024 * 1024);
        file.rdbuf()->pubsetbuf(io_buffer.data(), io_buffer.size());

        std::vector<LogRecord> local_records;

        local_records.reserve(total_size / 120);

        std::string line;
        uintmax_t bytes_read = 0;
        size_t line_counter = 0;

        while (std::getline(file, line)) {
            bytes_read += line.size() + 1;
            if(!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            LogRecord rec;
            if (parseLine(line, rec)) {
                local_records.push_back(std::move(rec));
            }

            if (++line_counter % 10000 == 0) {
                progress_.store(static_cast<float>(bytes_read) / static_cast<float>(total_size));
            }
        }

        records_ = std::move(local_records);

        auto end_time = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
        elapsed_ms_.store(ms);
        progress_.store(1.0f);
        is_parsing_.store(false);
    }


    std::thread worker_;
    std::atomic<bool> is_parsing_{false};
    std::atomic<float> progress_{0.0f};
    std::atomic<double> elapsed_ms_{0.0};
    std::string error_message_;
    std::vector<LogRecord> records_;
};