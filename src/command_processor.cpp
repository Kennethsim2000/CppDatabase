#include "command_processor.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "table_heap.h"
#include "tuple.h"
#include "value.h"

using namespace db;

namespace
{
    std::string trim(const std::string &value)
    {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
        {
            return "";
        }
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    std::string uppercase(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        return value;
    }

    // Split comma-separated values while keeping commas inside quoted strings.
    std::vector<std::string> split_values(const std::string &input)
    {
        std::vector<std::string> values;
        std::string current;
        bool quoted = false;

        for (std::size_t i = 0; i < input.size(); ++i)
        {
            const char ch = input[i];
            if (ch == '\'')
            {
                if (quoted && i + 1 < input.size() && input[i + 1] == '\'')
                {
                    current.push_back('\'');
                    ++i;
                }
                else
                {
                    quoted = !quoted;
                    current.push_back(ch);
                }
            }
            else if (ch == ',' && !quoted)
            {
                values.push_back(trim(current));
                current.clear();
            }
            else
            {
                current.push_back(ch);
            }
        }

        if (quoted)
        {
            throw std::invalid_argument("Unterminated string literal");
        }

        if (!trim(current).empty() || !input.empty())
        {
            values.push_back(trim(current));
        }
        return values;
    }

    std::string unquote(const std::string &value)
    {
        if (value.size() >= 2 && value.front() == '\'' && value.back() == '\'')
        {
            return value.substr(1, value.size() - 2);
        }
        return value;
    }

    TypeId parse_type(const std::string &type)
    {
        const std::string normalized = uppercase(trim(type));
        if (normalized == "INTEGER") return TypeId::INTEGER;
        if (normalized == "BIGINT") return TypeId::BIGINT;
        if (normalized == "BOOLEAN") return TypeId::BOOLEAN;
        if (normalized == "VARCHAR") return TypeId::VARCHAR;
        throw std::invalid_argument("Unsupported column type: " + type);
    }

    Value parse_value(const std::string &raw, TypeId type)
    {
        const std::string value = trim(raw);
        std::size_t consumed = 0;

        switch (type)
        {
        case TypeId::INTEGER:
        {
            const int parsed = std::stoi(value, &consumed);
            if (consumed != value.size()) throw std::invalid_argument("Invalid INTEGER value");
            return Value::Integer(parsed);
        }
        case TypeId::BIGINT:
        {
            const long long parsed = std::stoll(value, &consumed);
            if (consumed != value.size()) throw std::invalid_argument("Invalid BIGINT value");
            return Value::BigInt(parsed);
        }
        case TypeId::BOOLEAN:
        {
            const std::string normalized = uppercase(value);
            if (normalized == "TRUE") return Value::Boolean(true);
            if (normalized == "FALSE") return Value::Boolean(false);
            throw std::invalid_argument("BOOLEAN values must be TRUE or FALSE");
        }
        case TypeId::VARCHAR:
            if (value.size() < 2 || value.front() != '\'' || value.back() != '\'')
            {
                throw std::invalid_argument("VARCHAR values must be single-quoted");
            }
            return Value::Varchar(unquote(value));
        }

        throw std::invalid_argument("Unsupported value type");
    }

    std::string format_value(const Value &value)
    {
        switch (value.type())
        {
        case TypeId::INTEGER: return std::to_string(value.as_int());
        case TypeId::BIGINT: return std::to_string(value.as_bigint());
        case TypeId::BOOLEAN: return value.as_bool() ? "TRUE" : "FALSE";
        case TypeId::VARCHAR: return value.as_string();
        }
        return "";
    }
}

CommandProcessor::CommandProcessor(
    DiskManager &disk,
    BufferPoolManager &bpm,
    Catalog &catalog)
    : disk_(disk), bpm_(bpm), catalog_(catalog)
{
}

std::string CommandProcessor::execute(const std::string &command)
{
    const std::string input = trim(command);
    const std::string normalized = uppercase(input);

    if (normalized.rfind("CREATE TABLE ", 0) == 0)
    {
        const std::size_t open = input.find('(');
        const std::size_t close = input.find_last_of(')');
        if (open == std::string::npos || close == std::string::npos || close < open)
        {
            throw std::invalid_argument("Expected CREATE TABLE name (column TYPE, ...)");
        }

        const std::string name = trim(input.substr(12, open - 12));
        const auto definitions = split_values(input.substr(open + 1, close - open - 1));
        std::vector<Column> columns;
        for (const std::string &definition : definitions)
        {
            std::istringstream stream(definition);
            std::string column_name;
            std::string type;
            std::string extra;
            if (!(stream >> column_name >> type) || (stream >> extra))
            {
                throw std::invalid_argument("Each column must have a name and type");
            }
            columns.emplace_back(column_name, parse_type(type));
        }

        if (!catalog_.create_table(name, Schema(std::move(columns))))
        {
            throw std::invalid_argument("Unable to create table: " + name);
        }
        return "OK";
    }

    if (normalized.rfind("INSERT INTO ", 0) == 0)
    {
        const std::size_t values_pos = normalized.find(" VALUES ");
        if (values_pos == std::string::npos)
        {
            throw std::invalid_argument("Expected INSERT INTO table VALUES (...)");
        }

        const std::string name = trim(input.substr(12, values_pos - 12));
        const std::string values_part = trim(input.substr(values_pos + 8));
        if (values_part.size() < 2 || values_part.front() != '(' || values_part.back() != ')')
        {
            throw std::invalid_argument("Expected values inside parentheses");
        }

        const TableMetadata *metadata = catalog_.get_table(name);
        if (metadata == nullptr)
        {
            throw std::invalid_argument("Unknown table: " + name);
        }

        const Schema schema = metadata->schema;
        const auto raw_values = split_values(
            values_part.substr(1, values_part.size() - 2));
        if (raw_values.size() != schema.column_count())
        {
            throw std::invalid_argument("Inserted value count does not match table schema");
        }

        std::vector<Value> values;
        values.reserve(raw_values.size());
        for (std::size_t i = 0; i < raw_values.size(); ++i)
        {
            values.push_back(parse_value(raw_values[i], schema.column(i).type()));
        }

        TableHeap table(bpm_, catalog_, name);
        const RID rid = table.insert_tuple(Tuple(values, schema));
        if (rid.page_id == INVALID_PAGE_ID)
        {
            throw std::runtime_error("Failed to insert tuple");
        }
        return "OK";
    }

    if (normalized.rfind("SELECT * FROM ", 0) == 0)
    {
        const std::string name = trim(input.substr(14));
        const TableMetadata *metadata = catalog_.get_table(name);
        if (metadata == nullptr)
        {
            throw std::invalid_argument("Unknown table: " + name);
        }

        const Schema schema = metadata->schema;
        TableHeap table(bpm_, catalog_, name);
        std::ostringstream output;
        const std::vector<RID> rids = table.scan();
        for (const RID &rid : rids)
        {
            Tuple tuple;
            if (!table.get_tuple(rid, tuple))
            {
                continue;
            }

            for (std::size_t i = 0; i < metadata->schema.column_count(); ++i)
            {
                if (i != 0) output << " | ";
                output << format_value(tuple.get_value(schema, i));
            }
            output << '\n';
        }
        return output.str();
    }

    throw std::invalid_argument("Supported commands: CREATE TABLE, INSERT INTO, SELECT * FROM");
}
