#include <iostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <zlib.h>
#include <cstring>
#include <openssl/sha.h>
#include <vector>
#include <sys/socket.h>
#include <algorithm>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <time.h>
const char* pwd="PWD";
const char* wd=getenv(pwd);
std::string head_hash;
std::string getNextWord(std::string input, int &pos, const char* ch)
{
    std::string ret;
    while (pos<input.size() && strchr(ch, input[pos]))
        ++pos;
    while (pos<input.size() && !strchr(ch, input[pos]))
        ret.append(1, input[pos++]);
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
std::string decompressZLib (std::string compressed)
{
    uLong sz=compressed.size();
    uLongf dec_sz = sz*20;
    unsigned char *dec = (unsigned char*)malloc (dec_sz);
    int ret = uncompress(dec, &dec_sz, reinterpret_cast<const Bytef*>(compressed.data()), sz);
    if (ret!=Z_OK)
    {
        std::cerr << "Failed to decompress string\n";
        free(dec);
        _exit(EXIT_FAILURE);
    }
    std::string contents;
    for (int i=0;i<dec_sz;i++)
        contents.append(1, dec[i]);
    return contents;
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
        std::string compressed_str;
        for (int i=0;i<sz;i++)
            compressed_str.append(1, compressed[i]);
        std::string contents=decompressZLib(compressed_str);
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
std::string writeObjectToFile(std::string object, std::string path)
{
    unsigned char hsh[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(object.data()), object.size(), hsh);
    std::stringstream oss;
    for (int i=0;i<20;i++)
    {
        const unsigned char &ch=hsh[i];
        oss << std::hex << std::setfill('0') << std::setw(2) << (int)ch;
    }
    std::string hsh_string=oss.str();
    std::filesystem::create_directory(path+"/.git/objects/"+hsh_string.substr(0, 2));
    std::ofstream g(path+"/.git/objects/"+hsh_string.substr(0, 2)+"/"+hsh_string.substr(2, (int)hsh_string.size()-2));
    if (g.is_open())
    {
        uLongf comp_sz = compressBound(object.size());
        Bytef *comp=(Bytef*)malloc(comp_sz);
        int ret = compress(comp, &comp_sz, reinterpret_cast<const Bytef*>(object.data()), object.size());
        g.write((char*)comp, comp_sz);
        free(comp);
        g.close();
    }
    else
    {
        std::cerr << "Can't write tree because file won't open/create";
        _exit(EXIT_FAILURE);
    }
    return hsh_string;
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
std::string writeTree (std::string path)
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
    std::string hsh_string=writeObjectToFile(tree_content, path);
    return hsh_string;
}
void initGit (std::string path)
{
    try {
        std::filesystem::create_directory(path+"/.git");
        std::filesystem::create_directory(path+"/.git/objects");
        std::filesystem::create_directory(path+"/.git/refs");

        std::ofstream headFile(path+"/.git/HEAD");
        if (headFile.is_open()) {
            headFile << "ref: refs/heads/main\n";
            headFile.close();
        } else {
            std::cerr << "Failed to create .git/HEAD file.\n";
           _exit (EXIT_FAILURE);
        }

        std::cout << "Initialized git directory\n";
    } catch (const std::filesystem::filesystem_error& e) {
        std::cerr << e.what() << '\n';
        _exit(EXIT_FAILURE);
    }
}
std::pair<SSL*, std::vector<std::pair<std::string, std::string>>> lsRemote(std::string url)
{
    std::string header="GET "+url.substr(18, url.size()-18)+"/info/refs?service=git-upload-pack HTTP/1.1\r\nHost: github.com\r\nContent-Type: application/x-git-upload-pack-request\r\nUser-Agent: vicvic-git-client/2.67\r\nAccept: */*\r\n\r\n";
    int server_fd=socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd<0)
    {
        std::cerr << "Could not create socket.\n";
        _exit(EXIT_FAILURE);
    }
    sockaddr_in server_address;
    server_address.sin_family=AF_INET;
    addrinfo hints{};
    hints.ai_family=AF_INET;
    hints.ai_socktype=SOCK_STREAM;
    addrinfo *result;
    int status = getaddrinfo("github.com", nullptr, &hints, &result);
    if (status!=0)
    {
        std::cerr << gai_strerror(status) << "\n";
        _exit(EXIT_FAILURE);
    }
    char ip[INET_ADDRSTRLEN];
    auto* addr = (sockaddr_in*)result->ai_addr;
    inet_ntop(AF_INET, &addr->sin_addr, ip, INET_ADDRSTRLEN);
    freeaddrinfo(result);
    server_address.sin_port=htons(443);
    server_address.sin_addr.s_addr=inet_addr(ip);
    if (connect(server_fd, (sockaddr*)&server_address, sizeof(server_address))<0)
    {
        std::cerr << "Failed to connect to the GitHub server\n";
        _exit(EXIT_FAILURE);
    }
    SSL_CTX* ctx = SSL_CTX_new(TLS_client_method());
    SSL* ssl=SSL_new(ctx);
    SSL_set_fd(ssl, server_fd);
    SSL_set_tlsext_host_name(ssl, "github.com");
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
    SSL_CTX_set_default_verify_paths(ctx);
    SSL_set1_host(ssl, "github.com");
    if (SSL_connect(ssl)<=0)
    {
        ERR_print_errors_fp(stderr);
        _exit(EXIT_FAILURE);
    }
    int n=SSL_write(ssl, header.c_str(), header.size());
    char buff[4096];
    n=SSL_read(ssl, buff, sizeof(buff));
    std::string nxt_line="";
    int pos=0;
    std::vector<std::pair<std::string, std::string>> refs;
    while (!(nxt_line=getNextWord(std::string(buff), pos, "\n")).empty() && !(nxt_line.size()>=23 && nxt_line.substr(nxt_line.size()-23, 23)=="service=git-upload-pack"));
    while (!(nxt_line=getNextWord(std::string(buff), pos, "\n")).empty())
    {
        int pos2=0;
        std::string hsh = getNextWord(nxt_line, pos2, " ");
        hsh=hsh.substr(8, (int)hsh.size()-8);
        std::string name = getNextWord(nxt_line, pos2, " ");
        refs.push_back(std::make_pair(hsh, name));
        if (name=="HEAD")
            head_hash=hsh;
    }
    return {ssl, refs};
}
std::string fetchObjects (std::pair<SSL*, std::vector<std::pair<std::string, std::string>>>& input, std::string url)
{
    SSL* ssl=input.first;
    std::vector<std::pair<std::string, std::string>> refs=input.second;
    std::string header="POST "+url.substr(18, url.size()-18)+"/git-upload-pack HTTP/1.1\r\nUser-Agent:vicvic-git-client/2.0\r\nHost: github.com\r\nContent-Type: application/x-git-upload-pack-request\r\nConnection: close\r\n";
    std::string body="0032want "+refs[0].first+"\n00000009done\n";
    header+="Content-Length: "+std::to_string(body.size())+"\r\n\r\n";
    std::string req=header+body;
        SSL_write(ssl, req.c_str(), req.size());
        char buff[4096]={0};
        int n=SSL_read(ssl, buff, sizeof(buff));
        std::string nxt_line;
        int pos=0;
        std::string content="";
        for (int i=0;i<n;i++)
            content.append(1, buff[i]);
        while (!(nxt_line=getNextWord(content, pos, "\n")).empty() && !(nxt_line=="\r"));
        int sz=-1;
        std::string packfile;
        while (true)
        {
            sz=0;
            auto getDec = [&] (char x)
            {
                if (isdigit(x))
                    return x-'0';
                return x-'A'+10;
            };
            if (pos==(int)content.size()-1)
            {
                int n=SSL_read(ssl, buff, sizeof(buff));
                for (int i=0;i<n;i++)
                    content.append(1, buff[i]);
            }
            if (!(nxt_line=getNextWord(content, pos, "\n")).empty())
            {
                ++pos;
                nxt_line=nxt_line.substr(0, (int)nxt_line.size()-1);
                for (int i=0;i<nxt_line.size();i++)
                    sz+=(1 << (4*((int)nxt_line.size()-1-i)))*getDec(nxt_line[i]);
                while ((int)content.size()-pos<sz)
                {
                    int n=SSL_read(ssl, buff, sizeof(buff));
                    for (int i=0;i<n;i++)
                        content.append(1, buff[i]);
                }
                for (int i=pos;i<pos+sz;i++)
                    packfile.append(1, content[i]);
                pos+=sz+1;
            }
            if (sz==0)
                break;
        }
    return packfile;
}
void unpackObjects (std::string packfile, std::string path)
{
    packfile=packfile.substr(12, (int)packfile.size()-12);
    std::string ver=packfile.substr(0, 4);
    int object_number=0;
    for (int i=4;i<8;i++)
        object_number+=(1 << 8*(7-i))*packfile[i];
    int pos=8;
    std::vector<std::pair<std::string, std::string>> ref_deltas;
    bool ok=0;
    for (int i=0;i<object_number;i++)
    {
        int type=0;
        long long int sz=0;
        bool first=true;
        long long int offset=0;
        while (true)
        {
            if (first)
                type=(packfile[pos] & 0b01110000) >> 4, first=false, sz+=packfile[pos] & 0b00001111, offset+=4;
            else
                sz+=(packfile[pos] & 0b01111111) << offset, offset+=7;
            if (!(packfile[pos] & 0b10000000))
                break;
            ++pos;
        }
        ++pos;
        if (type==7)
        {
            std::string sha1=packfile.substr(pos, 20);
            std::stringstream oss;
            for (const auto & ch: sha1)
                oss << std::hex << std::setfill('0') << std::setw(2) << (int)(unsigned char)ch;
            ref_deltas.push_back({oss.str(), ""});
            pos+=20;
        }
        std::string file_content;
        while (true)
        {
            packfile=packfile.substr(pos, (long long int)packfile.size()-pos);
            pos=0;
            z_stream strm{};
            inflateInit(&strm);
            strm.next_in=reinterpret_cast<Bytef*>(packfile.data());
            strm.avail_in=(long long int)packfile.size();
            std::string file_content_part (sz, 0);
            strm.next_out = reinterpret_cast<Bytef*>(file_content_part.data());
            strm.avail_out=sz;
            int ret=inflate(&strm, Z_NO_FLUSH);
            pos+=strm.total_in;
            inflateEnd(&strm);
            file_content.append(file_content_part);
            if ((ret!=Z_OK && ret!=Z_STREAM_END) && !ok)
            {
                std::cerr << ret << " ", ok=1;
                std::cerr << type << " " << strm.avail_in << " " << strm.total_in << "\n";
            }
            if (ret==Z_STREAM_END)
            {
                break;
            }
        }
        if (type==1)
        {
            std::string commit="commit ";
            commit.append(std::to_string(file_content.size()));
            commit.append(1, 0x00);
            commit.append(file_content);
            writeObjectToFile(commit, path);
        }
        else if (type==2)
        {
            std::string tree="tree ";
            tree.append(std::to_string(file_content.size()));
            tree.append(1, 0x00);
            tree.append(file_content);
            writeObjectToFile(tree, path);
        }
        else if (type==3)
        {
            std::string blob="blob ";
            blob.append(std::to_string(file_content.size()));
            blob.append(1, 0x00);
            blob.append(file_content);
            writeObjectToFile(blob, path);
        }
        else if (type==4)
        {
            std::string tag="tag ";
            tag.append(std::to_string(file_content.size()));
            tag.append(1, 0x00);
            tag.append(file_content);
            writeObjectToFile(tag, path);
        }
        else if (type==7)
        {
            for (int i=0;i<file_content.size();i++)
                ref_deltas.back().second.append(1, file_content[i]);
        }
    }
    while (true)
    {
        bool ok=0;
        for (int i=0;i<ref_deltas.size();i++)
        {
            auto [sha, ref]= ref_deltas[i];
            FILE *f=fopen((path+"/.git/objects/"+sha.substr(0, 2)+"/"+sha.substr(2, (int)sha.size()-2)).c_str(), "r");
            if (f==NULL)
                continue;
            ok=1;
            fseek (f, 0, SEEK_END);
            int sz=ftell(f);
            rewind(f);
            char *con=(char*)malloc(sz);
            fread(con, 1, sz, f);
            fclose(f);
            std::string comp;
            for (int i=0;i<sz;i++)
                comp.append(1, con[i]);
            std::string dec=decompressZLib(comp);
            int pos2=0;
            std::string obj_content=getNextWord(dec, pos2, "\0");
            pos2++;
            obj_content=dec.substr(pos2, (int)dec.size()-pos2);
            std::string file_content;
            int pos=0;
            long long int base_size=0, result_size=0;
            int offset=0;
            while (true)
            {
                base_size +=(ref[pos] & 0x7F) << offset;
                if (!(ref[pos] & 0x80))
                    break;
                offset+=7;
                ++pos;
            }
            ++pos;
            offset=0;
            while (true)
            {
                result_size +=(ref[pos] & 0x7F) << offset;
                if (!(ref[pos] & 0x80))
                    break;
                offset+=7;
                ++pos;
            }
            ++pos;
            while (pos<ref.size())
            {
                if (!(ref[pos] & 0b10000000))
                {
                    int sz=ref[pos] & 0b01111111;
                    ++pos;
                    for (int i=0;i<sz;i++)
                        file_content.append(1, ref[i+pos]);
                    pos+=sz;
                }
                else
                {
                    long long int offset=0;
                    int sz=0;
                    ++pos;
                    int info_bit=(unsigned char)ref[pos-1];
                    for (int i=0;i<4;i++)
                        if (info_bit & (1 << i))
                            offset +=(long long int)(1 << 8ll*i)*(int)(unsigned char)ref[pos++];
                    for (int i=0;i<3;i++)
                        if (info_bit & (1 << (4+i)))
                            sz +=(1 << 8ll*i)*(int)(unsigned char)ref[pos++];
                    for (int i=offset;i<offset+sz;i++)
                        file_content.append(1, obj_content[i]);
                }
            }
            writeObjectToFile(file_content, path);
            ref_deltas.erase(std::next(ref_deltas.begin(), i));
            --i;
        }
        if (!ok)
            break;
    }
}
void writeBlob (std::string hsh, std::string path, std::string w_path)
{
    FILE *f=fopen((path+"/.git/objects/"+hsh.substr(0, 2)+"/"+hsh.substr(2, (int)hsh.size()-2)).c_str(), "r");
    if (f==NULL)
    {
        std::cerr << "File " << path+"/.git/objects/"+hsh.substr(0, 2)+"/"+hsh.substr(2, (int)hsh.size()-2) << " was not found";
        return;
    }
    fseek(f, 0, SEEK_END);
    int sz=ftell(f);
    rewind(f);
    char *content = (char*)malloc(sz);
    fread(content, 1, sz, f);
    fclose(f);
    std::string cont_str;
    for (int i=0;i<sz;i++)
        cont_str.append(1, content[i]);
    std::string dec=decompressZLib(cont_str);
    int pos=0;
    std::string file_content = getNextWord(dec, pos, "\0");
    pos++;
    file_content=dec.substr(pos, (int)dec.size()-pos);
    FILE *g=fopen((w_path).c_str(), "w");
    if (g==NULL)
    {
        std::cerr << "Write file " << w_path << " couldn't open\n";
        return;
    }
    fwrite(file_content.data(), 1, file_content.size(), g);
}
void writeFromTree (std::string hsh, std::string path, std::string w_path)
{
    FILE *f=fopen((path+"/.git/objects/"+hsh.substr(0, 2)+"/"+hsh.substr(2, (int)hsh.size()-2)).c_str(), "r");
    if (f==NULL)
    {
        std::cerr << "File " << path+"/.git/objects/"+hsh.substr(0, 2)+"/"+hsh.substr(2, (int)hsh.size()-2) << " was not found";
        return;
    }
    std::filesystem::create_directory(w_path);
    fseek(f, 0, SEEK_END);
    int sz=ftell(f);
    rewind(f);
    char *content = (char*)malloc(sz);
    fread(content, 1, sz, f);
    fclose(f);
    std::string cont_str;
    for (int i=0;i<sz;i++)
        cont_str.append(1, content[i]);
    std::string dec=decompressZLib(cont_str);
    int pos=0;
    std::string nxt_line = getNextWord(dec, pos, "\n");
    ++pos;
    while (pos<dec.size())
    {
        std::string mode = getNextWord(dec, pos, " ");
        std::string name = getNextWord(dec, pos, " \0");
        ++pos;
        std::string hsh_hex = dec.substr(pos, 20), hsh;
        pos+=20;
        std::stringstream oss;
        for (const auto& ch : hsh_hex)
            oss << std::hex << std::setfill('0') << std::setw(2) << (int)(unsigned char)ch;
        hsh=oss.str();
        if (mode=="40000")
            writeFromTree(hsh, path, w_path+"/"+name);
        else
        {
            writeBlob(hsh, path, w_path+"/"+name);
        }
    }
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

    if (command == "init")
    {
        initGit(".");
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
            for (int i=0;i<sz;i++)
                hash_pass.append(1, content[i]);
            std::string hsh_object=writeObjectToFile(hash_pass, ".");
            std::cout << hsh_object << "\n";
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
        std::string tree_hash = writeTree(".");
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
        std::string tree_hash = writeTree(".");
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
        std::string commit_hash=writeObjectToFile(commit_content, ".");
        std::cout << commit_hash << "\n";
    }
    else if (command == "clone")
    {
        std::string url = argv[2], path=argv[3];
        std::filesystem::create_directories(path);
        initGit(path);
        auto refs=lsRemote(url);
        auto objects=fetchObjects(refs, url);
        unpackObjects(objects, argv[3]);
        FILE *f=fopen((path+"/.git/objects/"+head_hash.substr(0, 2)+"/"+head_hash.substr(2, (int)head_hash.size()-2)).c_str(), "r");
        if (f==NULL)
        {
            std::cerr << "Couldn't open head commit";
            return EXIT_FAILURE;
        }
        fseek(f, 0, SEEK_END);
        int sz=ftell(f);
        rewind(f);
        char *content = (char*)malloc(sz);
        fread(content, 1, sz, f);
        fclose(f);
        std::string cont_str;
        for (int i=0;i<sz;i++)
            cont_str.append(1, content[i]);
        std::string dec=decompressZLib(cont_str);
        int pos=0;
        std::string tree_hsh;
        while (pos<dec.size())
        {
            std::string nxt_line = getNextWord(dec, pos, "\n");
            if (nxt_line.substr(0, 4)=="tree")
                tree_hsh=nxt_line.substr(5, 40);
        }
        writeFromTree(tree_hsh, path, path);
    }
    else {
        std::cerr << "Unknown command " << command << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
