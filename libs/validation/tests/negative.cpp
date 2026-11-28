#include <expected>
#include <meta>
#include <string>
import validation;

struct Bad
{
    [[= validation::NotBlank{}]]
    int value;
};
int main()
{
    Bad bad{ 1 };
    return validation::validate( bad ).has_value();
}
