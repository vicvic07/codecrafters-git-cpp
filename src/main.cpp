#include <iostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <zlib.h>
#include <cstring>
std::string getNextWord(std::string input, int &pos, const char* ch)
{
    std::string ret;
    while (pos<input.size() && strchr(ch, input[pos]))
        ++pos;
    while (pos<input.size() && !strchr(ch, input[pos]))
        ret+=input[pos++];
    return ret;
}
std::string getNextWordOppositeMatch(std::string input, int &pos, const char* ch)
{
    std::string ret;
    while (pos<input.size() && !strchr(ch, input[pos]))
        ++pos;
    while (pos<input.size() && strchr(ch, input[pos]))
        ret+=input[pos++];
    return ret;
}
int main(int argc, char *argv[])
{
    // Flush after every std::cout / std::cerr
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    // You can use print statements as follows for debugging, they'll be visible when running tests.
    std::cerr << "Logs from your program will appear here!\n";

    // TODO: Uncomment the code below to pass the first stage

    if (argc < 2) {
        std::cerr << "No command provided.\n";
        return EXIT_FAILURE;
    }

    std::string command = argv[1];

    if (command == "init") {
        try {
            std::filesystem::create_directory(".git");
            std::filesystem::create_directory(".git/objects");
            std::filesystem::create_directory(".git/refs");

            std::ofstream headFile(".git/HEAD");
            if (headFile.is_open()) {
                headFile << "ref: refs/heads/main\n";
                headFile.close();
            } else {
                std::cerr << "Failed to create .git/HEAD file.\n";
                return EXIT_FAILURE;
            }

            std::cout << "Initialized git directory\n";
        } catch (const std::filesystem::filesystem_error& e) {
            std::cerr << e.what() << '\n';
            return EXIT_FAILURE;
        }
    }
    else if (command == "cat-file")
    {
        FILE  *f=fopen((".git/objects/"+std::string(argv[3]).substr(0, 2)+"/"+std::string(argv[3]).substr(2, (int)std::string(argv[3]).size()-2)).c_str(), "rb");
        if (f!=NULL)
        {
            fseek (f, 0, SEEK_END);
            size_t sz=ftell(f);
            rewind(f);
            unsigned char *compressed = (unsigned char*)malloc(sz);
            fread(compressed, 1, sz, f);
            fclose(f);
            uLongf dec_sz = sz*10;
            unsigned char *dec = (unsigned char*)malloc (dec_sz);
            int ret = uncompress(dec, &dec_sz, compressed, sz);
            if (ret!=Z_OK)
            {
                std::cerr << "Failed to decompress blob\n";
                free(dec);
                free(compressed);
                return EXIT_FAILURE;
            }
            std::string contents;
            for (int i=0;i<dec_sz;i++)
                contents.append(1, dec[i]);
            int pos=0;
            /// just to get the blob
            std::string blob_content=getNextWord(contents, pos, " ");
            /// then I clear it
            blob_content="";
            int count=atoi(getNextWordOppositeMatch(contents, pos, "1234567890").c_str());
            for (int i=pos;i<pos+count;i++)
                blob_content.append(1, contents[i]);
            std::cout << blob_content;
        }
        else
            std::cerr << "Could not open " << ".git/objects/"+std::string(argv[3]).substr(0, 2)+"/"+std::string(argv[3]).substr(2, (int)std::string(argv[3]).size()-2) << "\n";
    }
    else {
        std::cerr << "Unknown command " << command << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
