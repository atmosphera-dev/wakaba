// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

#include "include/cef_resource_request_handler.h"

#include <string>

namespace wakaba {

// Answers a request with this, so that it never reaches the network.
CefRefPtr<CefResourceRequestHandler> answerWith(const QByteArray &data, const std::string &type,
                                                const CefResponse::HeaderMap &headers);

// Nothing is asked for, and nothing arrives.
CefRefPtr<CefResourceRequestHandler> refusal();

} // namespace wakaba
