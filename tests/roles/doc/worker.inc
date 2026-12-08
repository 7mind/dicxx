// Worker is a service that does its work in a thread and then asks the application to end.
class Worker {
  public:
    using dicxx_inject = void(dicxx::roles::ShutdownInitiator, dicxx::roles::Output);

    Worker(dicxx::roles::ShutdownInitiator shutdown, dicxx::roles::Output out) : shutdown_(shutdown), out_(out) {}

    dicxx::roles::Stop start(const dicxx::cli::EntrypointArgs&) {
        thread_ = std::jthread([this] {
            out_.print("work\n");
            shutdown_.initiate();  // done: the application may end
        });
        return dicxx::roles::Stop([this] {
            thread_.join();
            out_.print("stop\n");
        });
    }

  private:
    dicxx::roles::ShutdownInitiator shutdown_;
    dicxx::roles::Output out_;
    std::jthread thread_;
};
