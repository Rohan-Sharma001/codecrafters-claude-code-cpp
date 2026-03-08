#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
#include <sys/types.h>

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
    // Create a message vector
    json message_vector = json::array({
            {
                    {"role", "user"},
                    {"content", prompt}
                },
                });
    std::string read_json = R"({ "type": "function", "function": { "name": "Read", "description": "Read and return the contents of a file", "parameters": { "type": "object", "properties": { "file_path": { "type": "string", "description": "The path to the file to read" } }, "required": ["file_path"] } }})";
    std::string write_json = R"({ "type": "function", "function": { "name": "Write", "description": "Write content to a file", "parameters": { "type": "object", "required": ["file_path", "content"], "properties": { "file_path": { "type": "string", "description": "The path of the file to write to" }, "content": { "type": "string", "description": "The content to write to the file" } } } }})";
    std::string bash_json = R"({ "type": "function", "function": { "name": "Bash", "description": "Execute a shell command", "parameters": { "type": "object", "required": ["command"], "properties": { "command": { "type": "string", "description": "The command to execute" } } } }})";
    json tools_advert = json::array({
                            json::parse(read_json),
                            json::parse(write_json),
                            json::parse(bash_json)
                        });
    // JSON data to be sent
    json request_body = {
        {"model", "anthropic/claude-haiku-4.5"},
        {"messages", message_vector},
        {"tools", tools_advert}
    };
    // Send a POST request
    cpr::Response response = cpr::Post(
        cpr::Url{base_url + "/chat/completions"},
        cpr::Header{
            {"Authorization", "Bearer " + api_key},
            {"Content-Type", "application/json"}
        },
        cpr::Body{request_body.dump()}
    );
    // Response checking
    if (response.status_code != 200) {
        std::cerr << "HTTP error: " << response.status_code << std::endl;
        return 1;
    }
    // Convert plain response text to JSON object
    json result = json::parse(response.text);
    while (true) {
        bool tool_was_called = 0;
        if (!result.contains("choices") || result["choices"].empty()) {
            std::cerr << "No choices in response" << std::endl;
            return 1;
        }
        else if (result["choices"][0]["message"].contains("tool_calls")) {
            size_t tool_calls_array_size = result["choices"][0]["message"]["tool_calls"].size();
            if (tool_calls_array_size > 0) tool_was_called = 1;
            for (size_t i = 0; i < tool_calls_array_size; i++) {
                std::string tool_called = result["choices"][0]["message"]["tool_calls"][i]["function"]["name"].get<std::string>();
                std::string tool_call_id = result["choices"][0]["message"]["tool_calls"][i]["id"].get<std::string>();
                std::string content;
                std::string read_args = result["choices"][0]["message"]["tool_calls"][i]["function"]["arguments"].get<std::string>();
                json args = json::parse(read_args);

                if ("Read" == tool_called) {
                    std::string file_name = args["file_path"];
                    std::ifstream read_File(file_name);
                    std::stringstream file_buffer;
                    file_buffer << read_File.rdbuf();
                    content = file_buffer.str();
                } else if ("Write" == tool_called) {
                    std::string file_name_to_write = args["file_path"];
                    std::string file_content = args["content"];
                    
                    std::ofstream write_File(file_name_to_write);
                    if (!write_File.is_open()) {
                        std::cerr << "Couldn't open file for writing" << std::endl;
                        return 1;
                    }
                    write_File << file_content;
                    content = file_content;
                } else if ("Bash" == tool_called) {
                    std::string command_to_execute = args["command"];
                    FILE* pipe = popen(command_to_execute.c_str(), "r");
                    int fd = fileno(pipe);
                    if (!pipe) {
                        std::cerr << "Command \'" << command_to_execute << "\' could not be executed"  << std::endl;
                        return 1;
                    }
                    char output_buffer[8192];
                    ssize_t bytess;
                    while ((bytess = read(fd, output_buffer, sizeof(output_buffer))) > 0) {
                        content.append(output_buffer, bytess);
                    }
                }
                json toolreq = {
                    {"role", "tool"},
                    {"tool_call_id", tool_call_id},
                    {"content", content}
                };
                message_vector.push_back(result["choices"][0]["message"]);
                message_vector.push_back(toolreq);
            }
            request_body = {
                {"model", "anthropic/claude-haiku-4.5"},
                {"messages", message_vector},
                {"tools", tools_advert}
            };
            response = cpr::Post(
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
            result = json::parse(response.text);
        } else {
            std::cout << result["choices"][0]["message"]["content"].get<std::string>();
            std::cerr << "No more tool calls" << std::endl;
            return 0;
        }
    }
    // You can use print statements as follows for debugging, they'll be visible when running tests.
    std::cerr << "Logs from your program will appear here!" << std::endl;

    // TODO: Uncomment the line below to pass the first stage
    // if (!tool_was_called) std::cout << result["choices"][0]["message"]["content"].get<std::string>();

    return 0;
}
