#pragma once

#include <string>
#include <string_view>

#include "core/http.h"

// Signing in to a Mastodon instance with OAuth 2. The user approves turbotoot
// on the instance's web page, which then shows a code to paste into
// turbotoot. All calls block and throw ApiError.
namespace turbotoot::oauth {

// Makes the authorization page show the code instead of redirecting.
inline constexpr std::string_view outOfBandRedirect = "urn:ietf:wg:oauth:2.0:oob";
// What turbotoot asks to be allowed to do.
inline constexpr std::string_view scopes = "read write:statuses write:favourites write:bookmarks";

// The credentials an instance gives an application when it registers.
struct AppCredentials {
  std::string clientId;
  std::string clientSecret;
};

// Registers turbotoot with the instance at `baseUrl`, e.g. "https://mastodon.social".
AppCredentials registerApp(http::Client& client, const std::string& baseUrl, std::string_view appName,
                           std::string_view website);

// Returns the address of the page where the user approves turbotoot.
std::string authorizationUrl(const std::string& baseUrl, const AppCredentials& app);

// Exchanges the code shown by the authorization page for an access token.
std::string requestToken(http::Client& client, const std::string& baseUrl, const AppCredentials& app,
                         std::string_view code);

// Invalidates an access token.
void revokeToken(http::Client& client, const std::string& baseUrl, const AppCredentials& app,
                 std::string_view token);

}  // namespace turbotoot::oauth
