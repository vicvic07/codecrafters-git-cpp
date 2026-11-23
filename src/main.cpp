#include <iostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <zlib.h>
#include <cstring>
#include <openssl/sha.h>
#include <vector>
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
std::string blobFileContents (std::string path)
{
    std::string blob_content="";
    FILE  *f=fopen(path.c_str(), "rb");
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
            _exit(EXIT_FAILURE);
        }
        std::string contents;
        for (int i=0;i<dec_sz;i++)
            contents.append(1, dec[i]);
        return contents;
    }
    else
    {
        std::cerr << "Could not open " << path << " !\n";
        _exit(EXIT_FAILURE);
    }
    return blob_content;
}
std::string blobFromString (std::string whole_content)
{
    int pos=0;
    /// just to get the blob
    std::string blob_content=getNextWord(whole_content, pos, " ");
    /// then I clear it
    blob_content="";
    int count=atoi(getNextWordOppositeMatch(whole_content, pos, "1234567890").c_str());
    for (int i=pos;i<pos+count;i++)
        blob_content.append(1, whole_content[i]);
    return blob_content;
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
        std::string whole_content = blobFileContents(".git/objects/"+std::string(argv[3]).substr(0, 2)+"/"+std::string(argv[3]).substr(2, (int)std::string(argv[3]).size()-2));
        std::cout << blobFromString(whole_content);
    }
    else if (command == "hash-object")
    {
        FILE *f;
        if (f=fopen(argv[3], "r"))
        {
            fseek (f, 0, SEEK_END);
            size_t sz=ftell(f);
            rewind(f);
            unsigned char *content = (unsigned char*)malloc(sz);
            fread (content, 1, sz, f);
            fclose(f);
            unsigned char hsh[SHA_DIGEST_LENGTH];
            std::string hash_pass=("blob "+std::to_string(sz));
            hash_pass.append(1, 0x00);
            hash_pass.append(std::string((char*)content));
            std::cerr << hash_pass << "\n";
            SHA1 (reinterpret_cast<const unsigned char*>(hash_pass.data()), hash_pass.size(), hsh);
            std::stringstream oss;
            for (int i=0;i<SHA_DIGEST_LENGTH;i++)
            {
                const unsigned char &ch=hsh[i];
                oss << std::hex << std::setfill('0') << std::setw(2) << (int)ch;
            }
            std::cout << oss.str();
            std::string hsh_string=oss.str();
            std::filesystem::create_directory(".git/objects/"+hsh_string.substr(0, 2));
            std::ofstream g(".git/objects/"+hsh_string.substr(0, 2)+"/"+hsh_string.substr(2, (int)hsh_string.size()-2));
            if (g.is_open())
            {
                std::string file_content="";
                file_content="blob "+std::to_string(sz);
                file_content.append(1, 0x00);
                for (int i=0;i<sz;i++)
                    file_content.append(1, content[i]);
                uLongf comp_sz = compressBound(file_content.size());
                unsigned char *comp=(unsigned char*)malloc(comp_sz);
                int ret = compress(comp, &comp_sz, reinterpret_cast<const Bytef*>(file_content.c_str()), file_content.size());
                g.write((char*)comp, comp_sz);
            }
            else
            {
                std::cerr << "Couldn't open/create " << ".git/objects/"+hsh_string.substr(0, 2)+"/"+hsh_string.substr(2, (int)hsh_string.size()-2) << "\n";
                return EXIT_FAILURE;
            }
        }
        else
        {
            std::cerr << "Failed to open hash object file.\n";
            return EXIT_FAILURE;
        }
    }
    else {
        std::cerr << "Unknown command " << command << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
