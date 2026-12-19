#pragma once
#include "LogRecord.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <cstdint>

struct IpStat {
    std::string ip;
    size_t requests = 0;
    size_t error_requests = 0; // 4xx и 5xx
    uint64_t bytes = 0;
};

struct UrlStat {
    std::string url;
    size_t requests = 0;
    size_t server_errors = 0; // 5xx
};

struct AnalyticsReport {
    size_t total_requests = 0;
    size_t count_2xx = 0;
    size_t count_3xx = 0;
    size_t count_4xx = 0;
    size_t count_5xx = 0;
    uint64_t total_bytes = 0;
    size_t unique_ips = 0;

    std::vector<IpStat> top_ips;
    std::vector<UrlStat> top_broken_urls;
};

class LogAnalytics {
public:
    static AnalyticsReport buildReport(const std::vector<LogRecord>& records, size_t top_n = 10) {
        AnalyticsReport report;
        report.total_requests = records.size();
        if (records.empty()) return report;

        std::unordered_map<std::string, IpStat> ip_map;
        std::unordered_map<std::string, UrlStat> url_map;
        ip_map.reserve(records.size() / 10 + 16);
        url_map.reserve(records.size() / 10 + 16);

        for (const auto& r : records) {
            report.total_bytes += r.bytes_sent;

            bool is_error = false;
            if (r.status_code >= 200 && r.status_code < 300) {
                report.count_2xx++;
            } else if (r.status_code >= 300 && r.status_code < 400) {
                report.count_3xx++;
            } else if (r.status_code >= 400 && r.status_code < 500) {
                report.count_4xx++;
                is_error = true;
            } else if (r.status_code >= 500) {
                report.count_5xx++;
                is_error = true;
            }

            // Агрегация по IP
            auto& ip_entry = ip_map[r.ip];
            if (ip_entry.ip.empty()) ip_entry.ip = r.ip;
            ip_entry.requests++;
            ip_entry.bytes += r.bytes_sent;
            if (is_error) ip_entry.error_requests++;

            // Агрегация по URL (без query-параметров после '?', чтобы группировать эндпоинты)
            size_t q_pos = r.url.find('?');
            std::string base_url = (q_pos == std::string::npos) ? r.url : r.url.substr(0, q_pos);

            auto& url_entry = url_map[base_url];
            if (url_entry.url.empty()) url_entry.url = std::move(base_url);
            url_entry.requests++;
            if (r.status_code >= 500) url_entry.server_errors++;
        }

        report.unique_ips = ip_map.size();

        // Формируем Топ-N активных IP (поиск DDoS / ботов)
        report.top_ips.reserve(ip_map.size());
        for (auto& [key, val] : ip_map) {
            report.top_ips.push_back(std::move(val));
        }
        size_t ip_limit = std::min(top_n, report.top_ips.size());
        std::partial_sort(
            report.top_ips.begin(),
            report.top_ips.begin() + ip_limit,
            report.top_ips.end(),
            [](const IpStat& a, const IpStat& b) { return a.requests > b.requests; }
        );
        report.top_ips.resize(ip_limit);

        // Формируем Топ-N проблемных URL (по количеству 5xx ошибок)
        report.top_broken_urls.reserve(url_map.size());
        for (auto& [key, val] : url_map) {
            report.top_broken_urls.push_back(std::move(val));
        }
        size_t url_limit = std::min(top_n, report.top_broken_urls.size());
        std::partial_sort(
            report.top_broken_urls.begin(),
            report.top_broken_urls.begin() + url_limit,
            report.top_broken_urls.end(),
            [](const UrlStat& a, const UrlStat& b) {
                if (a.server_errors != b.server_errors) return a.server_errors > b.server_errors;
                return a.requests > b.requests;
            }
        );
        report.top_broken_urls.resize(url_limit);

        return report;
    }
};