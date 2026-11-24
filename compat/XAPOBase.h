/* Minimal CXAPOBase for mingw-w64.
 *
 * The DirectX SDK ships XAPOBase.h as a sample header implementing the boilerplate of IXAPO
 * (reference counting, format negotiation, locking). mingw has xapo.h with the interfaces but not that
 * helper class, and the decompiled sound DSP derives from it:
 *
 *     struct SDXA2Effect : public CXAPOBase, public IXAPOParameters
 *
 * Only what that code actually uses is implemented here: the constructor, refcounting, QueryInterface,
 * the format negotiation calls (permissive: accept what is offered) and frame-count conversion. The
 * process callbacks stay pure virtual so the engine's own implementations are the ones that run.
 */
#pragma once

#include <xapo.h>
#include <windows.h>

class CXAPOBase : public IXAPO
{
public:
    explicit CXAPOBase(const XAPO_REGISTRATION_PROPERTIES *pRegistrationProperties)
        : m_pRegistrationProperties(pRegistrationProperties), m_lReferenceCount(1) {}

    virtual ~CXAPOBase() {}

    // ---- IUnknown ----------------------------------------------------------
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObject)
    {
        if (!ppvObject)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IXAPO))
        {
            *ppvObject = static_cast<IXAPO *>(this);
            AddRef();
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef()
    {
        return (ULONG)InterlockedIncrement(&m_lReferenceCount);
    }

    STDMETHODIMP_(ULONG) Release()
    {
        LONG refs = InterlockedDecrement(&m_lReferenceCount);
        if (refs == 0)
            delete this;
        return (ULONG)refs;
    }

    // ---- IXAPO -------------------------------------------------------------
    STDMETHODIMP GetRegistrationProperties(XAPO_REGISTRATION_PROPERTIES **ppRegistrationProperties)
    {
        if (!ppRegistrationProperties)
            return E_POINTER;
        *ppRegistrationProperties = const_cast<XAPO_REGISTRATION_PROPERTIES *>(m_pRegistrationProperties);
        return S_OK;
    }

    STDMETHODIMP Initialize(const void *, UINT32)
    {
        return S_OK;
    }

    STDMETHODIMP_(void) Reset() {}

    STDMETHODIMP LockForProcess(UINT32, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS *,
                                UINT32, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS *)
    {
        return S_OK;
    }

    STDMETHODIMP_(void) UnlockForProcess() {}

    STDMETHODIMP IsInputFormatSupported(const WAVEFORMATEX *, const WAVEFORMATEX *,
                                        WAVEFORMATEX **ppSupportedInputFormat)
    {
        if (ppSupportedInputFormat)
            *ppSupportedInputFormat = nullptr;
        return S_OK;
    }

    STDMETHODIMP IsOutputFormatSupported(const WAVEFORMATEX *, const WAVEFORMATEX *,
                                         WAVEFORMATEX **ppSupportedOutputFormat)
    {
        if (ppSupportedOutputFormat)
            *ppSupportedOutputFormat = nullptr;
        return S_OK;
    }

    STDMETHODIMP_(UINT32) CalcInputFrames(UINT32 OutputFrameCount) { return OutputFrameCount; }
    STDMETHODIMP_(UINT32) CalcOutputFrames(UINT32 InputFrameCount) { return InputFrameCount; }

    // ---- helpers the decompiled code expects --------------------------------
    const XAPO_REGISTRATION_PROPERTIES *GetRegistrationProperties() const
    {
        return m_pRegistrationProperties;
    }

protected:
    const XAPO_REGISTRATION_PROPERTIES *m_pRegistrationProperties;
    LONG m_lReferenceCount;
};
