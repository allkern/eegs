/*
    This file is part of the Iris PlayStation 2 emulator project.
    Hosted at https://github.com/allkern/iris

    MIT License

    Copyright (c) 2026 Allkern/Lycoder (Lisandro Alarcón)

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
*/

#include <atomic>

#include "net.hpp"

namespace iris::net {

#ifndef _WIN32
static constexpr unsigned char g_cacert_data[] = {
#embed "../res/cacert.pem"
};
#endif

static void set_tls_options(CURL* curl) {
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

#ifdef _WIN32
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_REVOKE_BEST_EFFORT);
#else
    curl_blob blob = { (void*)g_cacert_data, sizeof(g_cacert_data), CURL_BLOB_COPY };

    curl_easy_setopt(curl, CURLOPT_CAINFO, nullptr);
    curl_easy_setopt(curl, CURLOPT_CAPATH, nullptr);
    curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &blob);
#endif
}

struct Session {
    CURL* curl = nullptr;
    std::atomic <bool> cancelled = false;
};

static int progress_callback(void* udata, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
    Session* session = (Session*)udata;

    return session->cancelled ? 1 : 0;
}

bool init(LogSource* log) {
    CURLcode res = curl_global_init(CURL_GLOBAL_DEFAULT);

    if (res != CURLE_OK) {
        iris_error(log, "curl_global_init() failed: {}", curl_easy_strerror(res));

        return false;
    }

    return true;
}

void cleanup() {
    curl_global_cleanup();
}

static size_t write_callback(void* ptr, size_t size, size_t nmemb, std::string* data) {
    data->append((char*)ptr, size * nmemb);

    return size * nmemb;
}

Session* open_session() {
    CURL* curl = curl_easy_init();

    if (!curl) {
        return nullptr;
    }

    Session* session = new Session();

    session->curl = curl;

    return session;
}

void close_session(Session* session) {
    if (!session) {
        return;
    }

    curl_easy_cleanup(session->curl);

    delete session;
}

void cancel(Session* session) {
    if (!session) {
        return;
    }

    session->cancelled = true;
}

DownloadResult download(Session* session, const std::string& url) {
    if (!session) {
        return { -1, "", "couldn't create a network session" };
    }

    if (session->cancelled) {
        return { -1, "", "the request was cancelled" };
    }

    CURL* curl = session->curl;

    std::string data;
    char error[CURL_ERROR_SIZE] = {};

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    set_tls_options(curl);
    curl_easy_setopt(curl, CURLOPT_CA_CACHE_TIMEOUT, 604800L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Iris");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &data);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_callback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, session);

    CURLcode result = curl_easy_perform(curl);

    long response_code = 0;

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, nullptr);

    if (result != CURLE_OK) {
        return { (int)response_code, "", error[0] ? error : curl_easy_strerror(result) };
    }

    return { (int)response_code, std::move(data), "" };
}

DownloadResult download(const std::string& url) {
    Session* session = open_session();

    DownloadResult result = download(session, url);

    close_session(session);

    return result;
}

}
