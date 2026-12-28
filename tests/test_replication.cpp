#include "FileSystem.h"
#include "ReplicaStore.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "FAIL " << __LINE__ << ": " #expr "\n"; return 1; } } while (0)

int main() {
    namespace fsys=std::filesystem;
    const auto dir=fsys::temp_directory_path()/
        ("vaultfs_p4_"+std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    fsys::create_directories(dir);
    auto p1=(dir/"disk1.bin").string();
    auto p2=(dir/"disk2.bin").string();
    auto p3=(dir/"disk3.bin").string();
    const std::string content(18000,'Q'); // 5 data blocks, exercises single-indirect pointers
    {
        VirtualDisk a(p1),b(p2),c(p3);
        CHECK(a.create() && a.open());
        ReplicaStore store(a,b,c);
        FileSystem files(a,&store);
        CHECK(files.format());
        CHECK(store.initialize(true));
        CHECK(store.isFresh());
        CHECK(files.bootstrapReplicas());
        CHECK(files.createFile("test.txt"));
        CHECK(files.writeFile("test.txt",content));
        std::string result;
        CHECK(files.readFile("test.txt",result) && result==content);
        CHECK(files.corruptFileBlock(1,"test.txt",0));
        CHECK(files.readFile("test.txt",result) && result==content);
        CHECK(store.lastRepairCount()==0); // final block is clean
        CHECK(files.corruptFileBlock(2,"test.txt",4));
        CHECK(files.corruptFileBlock(3,"test.txt",4));
        CHECK(files.readFile("test.txt",result) && result==content);
        CHECK(files.deleteFile("test.txt"));
        CHECK(files.createFile("persistent.txt"));
        CHECK(files.writeFile("persistent.txt","stored across restarts"));
    }
    {
        VirtualDisk a(p1),b(p2),c(p3);
        CHECK(a.open());
        ReplicaStore store(a,b,c);
        FileSystem files(a,&store);
        CHECK(files.mount() && store.initialize(true) && !store.isFresh());
        std::string result;
        CHECK(files.readFile("persistent.txt",result) && result=="stored across restarts");
        CHECK(files.corruptFileBlock(1,"persistent.txt",0));
        CHECK(files.corruptFileBlock(2,"persistent.txt",0));
        CHECK(files.readFile("persistent.txt",result) && result=="stored across restarts");
        CHECK(store.lastRepairCount()==2);
    }
    fsys::remove_all(dir);
    std::cout<<"Phase 4 replication, recovery, indirect addressing and restart: PASSED\n";
}
