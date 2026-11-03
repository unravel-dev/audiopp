#include "check.h"
#include "../../logger.h"
#include <string>

#include <al.h>

namespace audio
{
namespace detail
{
namespace openal
{

////////////////////////////////////////////////////////////
void al_check_error(const char* file, unsigned int line, const char* expression)
{
    // Get the last error
    ALenum err = alGetError();

    if(err != AL_NO_ERROR)
    {
        std::string file_string = file;
        std::string error = "Unknown error";
        std::string description = "No description";

        // Decode the error code
        switch(err)
        {
            case AL_INVALID_NAME:
            {
                error = "AL_INVALID_NAME";
                description = "A bad name (ID) has been specified.";
                break;
            }

            case AL_INVALID_ENUM:
            {
                error = "AL_INVALID_ENUM";
                description = "An unacceptable value has been specified for an enumerated argument.";
                break;
            }

            case AL_INVALID_VALUE:
            {
                error = "AL_INVALID_VALUE";
                description = "A numeric argument is out of range.";
                break;
            }

            case AL_INVALID_OPERATION:
            {
                error = "AL_INVALID_OPERATION";
                description = "The specified operation is not allowed in the current state.";
                break;
            }

            case AL_OUT_OF_MEMORY:
            {
                error = "AL_OUT_OF_MEMORY";
                description = "There is not enough memory left to execute the command.";
                break;
            }

            default:
            {
                error = "UNKNOWN_ERROR : " + std::to_string(err);
                description = "Unknown error.";
                break;
            }
        }

        // Log the error
        audio::error() << "An internal OpenAL call failed in "
                       << file_string.substr(file_string.find_last_of("\\/") + 1) << "("
                       << std::to_string(line) << ").\nExpression:\n   " << expression
                       << "\nError description:\n   " << error << "\n   " << description;
    }
}

} // namespace openal
} // namespace detail
} // namespace audio
