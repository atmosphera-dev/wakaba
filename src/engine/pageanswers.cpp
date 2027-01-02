// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageanswers.h"

#include "include/cef_stream.h"
#include "include/wrapper/cef_stream_resource_handler.h"

#include <utility>

namespace wakaba {

namespace {

class Answer : public CefResourceRequestHandler
{
public:
    Answer(QByteArray data, std::string type, CefResponse::HeaderMap headers)
        : m_data(std::move(data)), m_type(std::move(type)), m_headers(std::move(headers))
    {
    }

    CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                     CefRefPtr<CefRequest>) override
    {
        // Copies the data.
        const auto stream = CefStreamReader::CreateForData(m_data.data(), size_t(m_data.size()));
        return new CefStreamResourceHandler(200, "OK", m_type, m_headers, stream);
    }

private:
    QByteArray m_data;
    const std::string m_type;
    const CefResponse::HeaderMap m_headers;

    IMPLEMENT_REFCOUNTING(Answer);
};

class Refusal : public CefResourceRequestHandler
{
public:
    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest>, CefRefPtr<CefCallback>) override
    {
        return RV_CANCEL;
    }

private:
    IMPLEMENT_REFCOUNTING(Refusal);
};

} // namespace

CefRefPtr<CefResourceRequestHandler> answerWith(const QByteArray &data, const std::string &type,
                                                const CefResponse::HeaderMap &headers)
{
    return new Answer(data, type, headers);
}

CefRefPtr<CefResourceRequestHandler> refusal()
{
    return new Refusal;
}

} // namespace wakaba
