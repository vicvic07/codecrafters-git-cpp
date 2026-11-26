#include <iostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <zlib.h>
#include <cstring>
#include <openssl/sha.h>
#include <vector>
#include <algorithm>
const char* pwd="PWD";
const char* wd=getenv(pwd);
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
        uLongf dec_sz = sz*20;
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
std::string getMode(std::filesystem::directory_entry file)
{
    int code=0;
    if (file.is_symlink())
        code=120000;
    else if (file.is_directory())
        code=40000;
    else if (file.is_regular_file())
        code=100644;
    else
        code=100755;
    return std::to_string(code);
}
std::string blobHash (std::filesystem::directory_entry file)
{
    FILE *f=fopen(file.path().string().c_str(), "rb");
    if (f==NULL)
    {
        std::cerr << "Failed to open blob file";
        _exit(EXIT_FAILURE);
    }
    fseek(f, 0, SEEK_END);
    size_t sz=ftell(f);
    char* content=(char*)malloc(sz);
    rewind(f);
    fread(content, 1, sz, f);
    fclose(f);
    std::string blob="blob "+std::to_string(sz);
    blob.append(1, 0x00);
    for (int i=0;i<sz;i++)
        blob.append(1, content[i]);
    unsigned char hsh[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(blob.data()), blob.size(), hsh);
    std::string ret="";
    for (int i=0;i<SHA_DIGEST_LENGTH;i++)
        ret.append(1, (char)hsh[i]);
    return ret;
}
std::string treeHash (std::string dir)
{
    long long sz=0;
    std::vector<std::vector<std::string>> files;
    for (const auto& file : std::filesystem::directory_iterator(dir))
    {
        std::string code=getMode(file);
        std::string hsh="";
        std::string file_name=file.path().string().substr(dir.size()+1, (int)file.path().string().size()-dir.size()-1);
        if (code=="40000")
        {
            hsh=treeHash(file.path().string());
            int cnt=0;
            for (const auto& entry : std::filesystem::directory_iterator(file))
                ++cnt;
            if (!cnt)
                continue;
        }
        else
            hsh=blobHash(file);
        sz+=22+file_name.size()+code.size();
        files.push_back({code, file_name, hsh});
    }
    std::sort (files.begin(), files.end(), [&](std::vector<std::string> a, std::vector<std::string> b)
    {
        if (a[1]!=b[1])
            return a[1]<b[1];
        return a[0]<b[0];
    });
    std::string content = "tree "+std::to_string(sz);
    content.append(1, 0x00);
    for (const auto& data : files)
    {
        content.append(data[0]);
        content.append(1, ' ');
        content.append(data[1]);
        content.append(1, 0x00);
        content.append(data[2]);
    }
    unsigned char hsh[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(content.data()), content.size(), hsh);
    std::string ret="";
    for (int i=0;i<SHA_DIGEST_LENGTH;i++)
        ret.append(1, hsh[i]);
    return ret;
}
std::vector<std::vector<std::string>> getTree ()
{
    std::vector<std::vector<std::string>> files;
    for (const auto& file : std::filesystem::directory_iterator(wd))
    {
        std::string file_name=file.path().string().substr(strlen(wd)+1, (int)file.path().string().size()-strlen(wd)-1);
        if (file_name==".git")
            continue;
        std::string code=getMode(file);
        std::string hash="";
        if (code=="40000")
            hash=treeHash(file.path().string());
        else
            hash=blobHash(file);
        files.push_back({code, file_name, hash});
    }
    std::sort(files.begin(), files.end(), [&] (std::vector<std::string> a, std::vector<std::string> b)
    {
        if (a[1]!=b[1])
            return a[1]<b[1];
        return a[0]<b[0];
    });
    return files;
}
std::string writeTree ()
{
    auto tree = getTree();
    std::string content="";
    for (const auto& file : tree)
    {
        content.append(file[0]);
        content.append(" "+file[1]);
        content.append(1, 0x00);
        content.append(file[2]);
    }
    int sz=content.size();
    std::string tree_content="tree "+std::to_string(sz);
    tree_content.append(1, 0x00);
    tree_content.append(content);
    unsigned char hsh[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(tree_content.data()), tree_content.size(), hsh);
    std::stringstream oss;
    for (int i=0;i<20;i++)
    {
        const unsigned char &ch=hsh[i];
        oss << std::hex << std::setfill('0') << std::setw(2) << (int)ch;
    }
    std::string hsh_string=oss.str();
    std::filesystem::create_directory(".git/objects/"+hsh_string.substr(0, 2));
    std::ofstream g(".git/objects/"+hsh_string.substr(0, 2)+"/"+hsh_string.substr(2, (int)hsh_string.size()-2));
    if (g.is_open())
    {
        uLongf comp_sz = compressBound(tree_content.size());
        Bytef *comp=(Bytef*)malloc(comp_sz);
        int ret = compress(comp, &comp_sz, reinterpret_cast<const Bytef*>(tree_content.data()), tree_content.size());
        g.write((char*)comp, comp_sz);
    }
    else
    {
        std::cerr << "Can't write tree because file won't open/create";
        _exit(EXIT_FAILURE);
    }
    return hsh_string;
}
int main(int argc, char *argv[])
{
    // Flush after every std::cout / std::cerr
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    // You can use print statements as follows for debugging, they'll be visible when running tests.
    std::cerr << "Logs from your program will appear here!\n";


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
    else if (command == "ls-tree")
    {
        bool only_name=0;
        if (argc>=2 && strcmp(argv[1], "--name-only"))
            only_name=1;
        auto tree = getTree();
        for (const auto& file : tree)
        {
            if (only_name)
                std::cout << file[1] << "\n";
            else
                std::cout << file[0] << " " << file[1] << " " << file[2] << "\n";
        }
    }
    else if (command=="write-tree")
    {
        std::string tree_hash = writeTree();
        std::cout << tree_hash << "\n";
    }
    else if (command == "commit-tree")
    {
        std::string commit_msg, tree_sha=argv[2], commit_sha, email="gigel67@yahoo.com", name="gigel67", time_since_epoch="67676767", offset="+0300";
        bool is_child=0;
        for (int i=2;i<argc;i++)
        {
            if (strcmp(argv[i], "-p")==0)
                commit_sha=argv[i+1], is_child=1;
            else if (strcmp(argv[i], "-m")==0)
                commit_msg=argv[i+1];
        }
        std::string tree_hash = writeTree();
        std::string commit_content="commit ";
        std::string body="tree ";
        body.append(tree_hash);
        body.append(1, '\n');
        if (is_child)
            body.append("parent "+commit_sha+"\n");
        else
            body.append("parent "+tree_hash+"\n");
        body.append("author "+name+"<"+email+"> "+time_since_epoch+" "+offset+"\n");
        body.append("committer "+name+"<"+email+"> "+time_since_epoch+" "+offset+"\n\n");
        body.append(commit_msg+"\n");
        commit_content.append(std::to_string(body.size()));
        commit_content.append(1, 0x00);
        commit_content.append(body);
        unsigned char hsh[SHA_DIGEST_LENGTH];
        SHA1(reinterpret_cast<const unsigned char*>(commit_content.data()), commit_content.size(), hsh);
        std::stringstream oss;
        for (int i=0;i<SHA_DIGEST_LENGTH;i++)
        {
            const unsigned char &ch=hsh[i];
            oss << std::hex << std::setfill('0') << std::setw(2) << (int)ch;
        }
        std::cout << oss.str();
        std::string commit_hash=oss.str();
        std::filesystem::create_directory(".git/objects/"+commit_hash.substr(0, 2));
        FILE *f=fopen((".git/objects/"+commit_hash.substr(0, 2)+"/"+commit_hash.substr(2, (int)commit_hash.size()-2)).c_str(), "w");
        if (f==NULL)
        {
            std::cerr << "Couldn't create commit object for hash: " << commit_hash << "\n";
            fclose(f);
            return EXIT_FAILURE;
        }
        uLongf comp_sz=compressBound(commit_content.size());
        Bytef *comp=(Bytef*)malloc(comp_sz);
        int ret=compress(comp, &comp_sz, reinterpret_cast<const Bytef*>(commit_content.data()), commit_content.size());
        if (ret!=Z_OK)
        {
            std::cerr << "Compression failed for commit with hash: " << commit_hash << "\n";
            free(comp);
            return EXIT_FAILURE;
        }
        fwrite(comp, 1, comp_sz, f);
        fclose(f);
    }
    else {
        std::cerr << "Unknown command " << command << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
