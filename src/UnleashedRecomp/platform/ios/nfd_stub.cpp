#include <nfd.h>

namespace
{
constexpr const char *UnsupportedMessage =
    "Native file pickers are unavailable in the bundled-data iOS build.";
}

extern "C"
{
nfdresult_t NFD_Init(void)
{
    return NFD_OKAY;
}

void NFD_Quit(void)
{
}

const char *NFD_GetError(void)
{
    return UnsupportedMessage;
}

nfdresult_t NFD_OpenDialogMultipleN(const nfdpathset_t **outPaths,
                                    const nfdnfilteritem_t *,
                                    nfdfiltersize_t,
                                    const nfdnchar_t *)
{
    if (outPaths != nullptr)
    {
        *outPaths = nullptr;
    }

    return NFD_ERROR;
}

nfdresult_t NFD_PickFolderMultipleN(const nfdpathset_t **outPaths,
                                    const nfdnchar_t *)
{
    if (outPaths != nullptr)
    {
        *outPaths = nullptr;
    }

    return NFD_ERROR;
}

nfdresult_t NFD_PathSet_GetCount(const nfdpathset_t *, nfdpathsetsize_t *count)
{
    if (count != nullptr)
    {
        *count = 0;
    }

    return NFD_ERROR;
}

nfdresult_t NFD_PathSet_GetPathN(const nfdpathset_t *,
                                 nfdpathsetsize_t,
                                 nfdnchar_t **outPath)
{
    if (outPath != nullptr)
    {
        *outPath = nullptr;
    }

    return NFD_ERROR;
}

void NFD_PathSet_FreePathN(const nfdnchar_t *)
{
}

void NFD_PathSet_Free(const nfdpathset_t *)
{
}
}
