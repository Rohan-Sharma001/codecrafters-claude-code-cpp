#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

int main(int argc, char* argv[]) {
    if (argc < 3 || std::string(argv[1]) != "-p") {
        std::cerr << "Expected first argument to be '-p'" << std::endl;
        return 1;
    }

    std::string prompt = argv[2];

    if (prompt.empty()) {
        std::cerr << "Prompt must not be empty" << std::endl;
        return 1;
    }

    const char* api_key_env = std::getenv("OPENROUTER_API_KEY");
    const char* base_url_env = std::getenv("OPENROUTER_BASE_URL");

    std::string api_key = api_key_env ? api_key_env : "";
    std::string base_url = base_url_env ? base_url_env : "https://openrouter.ai/api/v1";

    if (api_key.empty()) {
        std::cerr << "OPENROUTER_API_KEY is not set" << std::endl;
        return 1;
    }
    std::string read_json = R"({ "type": "function", "function": { "name": "Read", "description": "Read and return the contents of a file", "parameters": { "type": "object", "properties": { "file_path": { "type": "string", "description": "The path to the file to read" } }, "required": ["file_path"] } }})";
    json request_body = {
        {"model", "anthropic/claude-haiku-4.5"},
        {
            "messages",
            json::array({
            {
                    {"role", "user"},
                    {"content", prompt}
                }
            })
        },
        {"tools", json::array({json::parse(read_json)})}
    };

    cpr::Response response = cpr::Post(
        cpr::Url{base_url + "/chat/completions"},
        cpr::Header{
            {"Authorization", "Bearer " + api_key},
            {"Content-Type", "application/json"}
        },
        cpr::Body{request_body.dump()}
    );

    if (response.status_code != 200) {
        std::cerr << "HTTP error: " << response.status_code << std::endl;
        return 1;
    }

    json result = json::parse(response.text);
    bool tool_was_called = 0;
    if (!result.contains("choices") || result["choices"].empty()) {
        std::cerr << "No choices in response" << std::endl;
        return 1;
    }
    else if (result["choices"][0]["message"].contains("tool_calls")) {
        tool_was_called = 1;
        std::string tool_called = result["choices"][0]["message"]["tool_calls"][0]["function"]["name"].get<std::string>();

        if ("Read" == tool_called) {
            // extract argument string
            std::string read_args = result["choices"][0]["message"]["tool_calls"][0]["function"]["arguments"].get<std::string>();
            // get the index file path starts from
            std::cout << read_args << std::endl;
            size_t pos_file_name = read_args.find('/');
            // get the file path as substring of argument string
            std::string file_name = read_args.substr(pos_file_name, read_args.size()-pos_file_name);
            std::ifstream readFile(file_name);
            std::string tempString;
            while (getline(readFile, tempString)) {
                std::cout << tempString << std::endl;
            }
        }
    }

    // You can use print statements as follows for debugging, they'll be visible when running tests.
    std::cerr << "Logs from your program will appear here!" << std::endl;

    // TODO: Uncomment the line below to pass the first stage
    if (!tool_was_called) std::cout << result["choices"][0]["message"]["content"].get<std::string>();

    return 0;
}
