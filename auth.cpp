#include "auth.h"
#include "fileio.h"
#include "unicode_letters.h"
#include "utf8.h"
#include "v2/crypto.h"

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace auth
{
namespace
{
    std::string USERS_FILE = "users.dat";

    struct User
    {
        std::string login;
        std::uint64_t hash = 0;
        inator::Bytes record;
    };

    // Только для чтения старых записей из версии 1.1.
    // FNV-1a не является безопасной функцией хэширования паролей.
    std::uint64_t hashPassword(const std::string &password)
    {
        std::uint64_t hash = 14695981039346656037ULL;
        for (unsigned char byte : password)
        {
            hash ^= byte;
            hash *= 1099511628211ULL;
        }
        return hash;
    }

    void validateLogin(const std::string &login)
    {
        if (login.empty())
            throw std::invalid_argument("Логин слишком короткий");
        if (login.size() > 255)
            throw std::invalid_argument("Логин слишком длинный");
        for (unsigned char byte : login)
        {
            const bool allowed = (byte >= '0' && byte <= '9') ||
                                 (byte >= 'a' && byte <= 'z') ||
                                 (byte >= 'A' && byte <= 'Z');
            if (!allowed)
                throw std::invalid_argument("Логин может содержать только цифры и латинские буквы");
        }
    }

    bool isLetter(std::uint32_t codePoint)
    {
        std::size_t left = 0;
        std::size_t right = unicode::kLetterRangeCount;
        while (left < right)
        {
            const std::size_t middle = left + (right - left) / 2;
            const auto &range = unicode::kLetterRanges[middle];
            if (codePoint < range.first)
                right = middle;
            else if (codePoint > range.last)
                left = middle + 1;
            else
                return true;
        }
        return false;
    }

    void validatePassword(const std::string &password)
    {
        const auto codePoints = utf8::decode(password);
        if (codePoints.size() < 8)
            throw std::invalid_argument("Пароль должен быть не короче 8 символов");

        bool hasDigit = false;
        bool hasLetter = false;
        for (std::uint32_t codePoint : codePoints)
        {
            if (codePoint >= '0' && codePoint <= '9')
                hasDigit = true;
            if (isLetter(codePoint))
                hasLetter = true;
        }
        if (!hasDigit || !hasLetter)
            throw std::invalid_argument("Пароль должен содержать цифры и буквы");
    }

    // 1.1: длина, логин, FNV. 2.0: 00 02, длина, логин, соль и PBKDF2.
    void saveUsers(const std::vector<User> &users)
    {
        std::vector<unsigned char> bytes;
        for (const User &user : users)
        {
            if (!user.record.empty()) { bytes.push_back(0); bytes.push_back(2); }
            bytes.push_back(static_cast<unsigned char>(user.login.size()));
            bytes.insert(bytes.end(), user.login.begin(), user.login.end());
            if (!user.record.empty()) {
                inator::append(bytes, user.record);
                continue;
            }
            for (int shift = 56; shift >= 0; shift -= 8)
                bytes.push_back(static_cast<unsigned char>((user.hash >> shift) & 0xFF));
        }
        fileio::writeFile(USERS_FILE, bytes);
    }

    std::vector<User> loadUsers()
    {
        std::error_code statusError;
        const auto path = std::filesystem::u8path(USERS_FILE);
        const bool exists = std::filesystem::exists(path, statusError);
        if (statusError)
            throw std::runtime_error("Не удалось проверить файл пользователей: " + statusError.message());
        if (!exists)
            return {};

        const auto bytes = fileio::readFile(USERS_FILE, 4 * inator::MiB);
        if (bytes.empty())
            throw std::runtime_error("Файл пользователей повреждён: файл пуст");

        std::vector<User> users;
        std::size_t position = 0;
        while (position < bytes.size())
        {
            bool modern = bytes[position] == 0;
            if (modern) {
                if (bytes.size() - position < 3 || bytes[position + 1] != 2)
                    throw std::runtime_error("Неизвестный формат записи users.dat");
                position += 2;
            }
            const std::size_t length = bytes[position++];
            if (length == 0 || position + length + (modern ? 48 : 8) > bytes.size())
                throw std::runtime_error("Файл пользователей повреждён: нарушена длина записи");

            User user;
            user.login.assign(bytes.begin() + static_cast<std::ptrdiff_t>(position),
                              bytes.begin() + static_cast<std::ptrdiff_t>(position + length));
            position += length;
            try
            {
                validateLogin(user.login);
            }
            catch (const std::invalid_argument &)
            {
                throw std::runtime_error("Файл пользователей повреждён: некорректный логин");
            }
            for (const User &existing : users)
            {
                if (existing.login == user.login)
                    throw std::runtime_error("Файл пользователей повреждён: повторяющийся логин");
            }

            if (modern) {
                user.record = inator::part(bytes, position, 48);
                position += 48;
            } else {
                for (int i = 0; i < 8; ++i)
                    user.hash = (user.hash << 8) | bytes[position++];
            }
            users.push_back(user);
        }
        return users;
    }
}

void setUserFile(const std::string& path) { USERS_FILE = path; }

void registerUser(const std::string &userLogin, const std::string &password)
{
    validateLogin(userLogin);
    validatePassword(password);

    auto users = loadUsers();
    for (const User &user : users)
    {
        if (user.login == userLogin)
            throw std::runtime_error("Логин уже занят");
    }

    User user;
    user.login = userLogin;
    user.record = inator::crypto::passwordRecord(userLogin, password);
    users.push_back(user);
    saveUsers(users);
}

bool login(const std::string &userLogin, const std::string &password)
{
    const auto users = loadUsers();
    for (const User &user : users)
    {
        if (user.login == userLogin) {
            if (!user.record.empty()) return inator::crypto::checkRecord(userLogin, password, user.record);
            return hashPassword(userLogin + ":" + password) == user.hash;
        }
    }
    return false;
}

} // namespace auth
