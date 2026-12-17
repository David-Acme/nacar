struct ExternalSource
{
  virtual ~ExternalSource() = default;
  virtual int getText(int start, int length, int flags) = 0;
};

struct Source final : ExternalSource
{
  int getText(int start, int length, int flags) override
  {
    return start + length + flags;
  }
};
