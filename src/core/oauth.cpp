#include "core/oauth.h"

#include <nlohmann/json.hpp>

#include "core/api_backend.h"
#include "core/error.h"

namespace turbotoot::oauth {
namespace {

nlohmann::json parseObject(const std::string& body) {
  try {
    nlohmann::json document = nlohmann::json::parse(body);
    if (document.is_object()) return document;
  } catch (const nlohmann::json::exception&) {
  }
  throw ApiError(ErrorKind::Parse, "expected a JSON object");
}

std::string requiredString(const nlohmann::json& object, const char* key) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_string() || it->get_ref<const std::string&>().empty())
    throw ApiError(ErrorKind::Parse, std::string("no ") + key + " in the response");
  return it->get<std::string>();
}

http::Response postForm(http::Client& client, std::string url, const http::Parameters& params) {
  http::Request request;
  request.method = "POST";
  request.url = std::move(url);
  request.headers = {{"Content-Type", "application/x-www-form-urlencoded"},
                     {"Accept", "application/json"}};
  request.body = http::formEncode(params);
  return client.send(request);
}

}  // namespace

AppCredentials registerApp(http::Client& client, const std::string& baseUrl, std::string_view appName,
                           std::string_view website) {
  const http::Response response = postForm(client, baseUrl + "/api/v1/apps",
                                           {{"client_name", appName},
                                            {"redirect_uris", outOfBandRedirect},
                                            {"scopes", scopes},
                                            {"website", website}});
  checkResponse(response, false);
  const nlohmann::json app = parseObject(response.body);
  return {requiredString(app, "client_id"), requiredString(app, "client_secret")};
}

std::string authorizationUrl(const std::string& baseUrl, const AppCredentials& app) {
  return baseUrl + "/oauth/authorize" +
         http::queryString({{"response_type", "code"},
                            {"client_id", app.clientId},
                            {"redirect_uri", outOfBandRedirect},
                            {"scope", scopes}});
}

std::string requestToken(http::Client& client, const std::string& baseUrl, const AppCredentials& app,
                         std::string_view code) {
  const http::Response response = postForm(client, baseUrl + "/oauth/token",
                                           {{"grant_type", "authorization_code"},
                                            {"code", code},
                                            {"client_id", app.clientId},
                                            {"client_secret", app.clientSecret},
                                            {"redirect_uri", outOfBandRedirect},
                                            {"scope", scopes}});
  // A wrong or expired code is answered with 400 or 401 and "invalid_grant".
  if (response.status == 400 || response.status == 401)
    throw ApiError(Error{ErrorKind::Unauthorized, "the instance did not accept the code",
                         response.status, std::nullopt});
  checkResponse(response, false);
  return requiredString(parseObject(response.body), "access_token");
}

void revokeToken(http::Client& client, const std::string& baseUrl, const AppCredentials& app,
                 std::string_view token) {
  checkResponse(postForm(client, baseUrl + "/oauth/revoke",
                         {{"client_id", app.clientId},
                          {"client_secret", app.clientSecret},
                          {"token", token}}),
                false);
}

}  // namespace turbotoot::oauth
